#include "lcd_i2c.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"
#include <cstdio>

static const uint8_t ROW_OFFSETS[LCD_ROWS] = {LCD_ROW0_OFFSET, LCD_ROW1_OFFSET};

static esp_err_t setLine(gpio_num_t pin, uint32_t level) {

    esp_err_t ret = ESP_OK;

    ret = gpio_set_level(pin, level);
    if (ret == ESP_OK) {
        esp_rom_delay_us(LCD_RECOVERY_DELAY_US);
    }

    return ret;
}

static esp_err_t configureBusPins(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    ret = gpio_set_direction(sdaPin, GPIO_MODE_INPUT_OUTPUT_OD);
    if (ret == ESP_OK) {
        ret = gpio_set_direction(sclPin, GPIO_MODE_INPUT_OUTPUT_OD);
        if (ret == ESP_OK) {
            ret = gpio_set_pull_mode(sdaPin, GPIO_PULLUP_ONLY);
            if (ret == ESP_OK) {
                ret = gpio_set_pull_mode(sclPin, GPIO_PULLUP_ONLY);
            }
        }
    }

    return ret;
}

static esp_err_t releaseBus(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    ret = configureBusPins(sdaPin, sclPin);
    if (ret == ESP_OK) {
        ret = setLine(sdaPin, 1);
        if (ret == ESP_OK) {
            ret = setLine(sclPin, 1);
        }
    }

    return ret;
}

static esp_err_t clockOutSlave(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    for (int i = 0; (i < LCD_RECOVERY_CLOCKS) && (ret == ESP_OK) && (gpio_get_level(sdaPin) == 0); i++) {
        ret = setLine(sclPin, 0);
        if (ret == ESP_OK) {
            ret = setLine(sclPin, 1);
        }
    }

    return ret;
}

static esp_err_t sendStopCondition(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    ret = setLine(sdaPin, 0);
    if (ret == ESP_OK) {
        ret = setLine(sclPin, 1);
        if (ret == ESP_OK) {
            ret = setLine(sdaPin, 1);
        }
    }

    return ret;
}

static esp_err_t i2cBusRecover(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    ret = releaseBus(sdaPin, sclPin);
    if (ret == ESP_OK) {
        ret = clockOutSlave(sdaPin, sclPin);
        if (ret == ESP_OK) {
            ret = sendStopCondition(sdaPin, sclPin);
        }
    }

    return ret;
}

// One complete I2C transfer: address + write bit, then the byte //
esp_err_t LcdI2c::i2cWriteByte(uint8_t data) {

    esp_err_t ret = ESP_OK;

    ret = i2c_master_write_to_device(port_, addr_, &data, 1, pdMS_TO_TICKS(LCD_I2C_TIMEOUT_MS));

    return ret;
}

// E goes high then low, the display takes the data lines when E falls //
esp_err_t LcdI2c::pulseEnable(uint8_t data) {

    esp_err_t ret = ESP_OK;

    ret = i2cWriteByte(data | LCD_BIT_ENABLE);
    if (ret == ESP_OK) {
        esp_rom_delay_us(LCD_ENABLE_PULSE_US);
        ret = i2cWriteByte(data & (uint8_t) ~LCD_BIT_ENABLE);
        if (ret == ESP_OK) {
            esp_rom_delay_us(LCD_COMMAND_DELAY_US);
        }
    }

    return ret;
}

// Sends 4 bits: put them on the data lines first, then pulse E //
esp_err_t LcdI2c::sendNibble(uint8_t nibble, bool isData) {

    esp_err_t ret = ESP_OK;
    uint8_t data = 0;

    data = (uint8_t)((nibble & LCD_DATA_MASK) | LCD_BIT_BACKLIGHT);
    if (isData) {
        data |= LCD_BIT_RS;
    }

    ret = i2cWriteByte(data);
    if (ret == ESP_OK) {
        ret = pulseEnable(data);
    }

    return ret;
}

// A byte goes out as two nibbles, the upper one first //
esp_err_t LcdI2c::sendByte(uint8_t value, bool isData) {

    esp_err_t ret = ESP_OK;

    ret = sendNibble(value & LCD_DATA_MASK, isData);
    if (ret == ESP_OK) {
        ret = sendNibble((uint8_t)(value << 4) & LCD_DATA_MASK, isData);
    }

    return ret;
}

// RS = 0, the byte is a command //
esp_err_t LcdI2c::command(uint8_t cmd) {

    esp_err_t ret = ESP_OK;

    ret = sendByte(cmd, false);

    return ret;
}

// RS = 1, the byte is a character //
esp_err_t LcdI2c::writeData(uint8_t value) {

    esp_err_t ret = ESP_OK;

    ret = sendByte(value, true);

    return ret;
}

// Configures and installs the I2C driver on the bus //
esp_err_t LcdI2c::installDriver(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;
    i2c_config_t conf = {};

    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = sdaPin;
    conf.scl_io_num = sclPin;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.master.clk_speed = LCD_I2C_CLOCK_HZ;

    ret = i2c_param_config(port_, &conf);
    if (ret == ESP_OK) {
        ret = i2c_driver_install(port_, conf.mode, 0, 0, 0);
        if (ret == ESP_OK) {
            driverInstalled_ = true;
        }
    }

    return ret;
}

// Removes the old driver (if any), frees the bus, installs a fresh driver //
esp_err_t LcdI2c::initBus(gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    if (driverInstalled_) {
        ret = i2c_driver_delete(port_);
        if (ret == ESP_OK) {
            driverInstalled_ = false;
        }
    }

    if (ret == ESP_OK) {
        ret = i2cBusRecover(sdaPin, sclPin);
        if (ret == ESP_OK) {
            ret = installDriver(sdaPin, sclPin);
        }
    }

    return ret;
}

// Datasheet wake-up: 8-bit mode three times puts the display in a known state, then switch to 4-bit //
esp_err_t LcdI2c::wakeUp() {

    esp_err_t ret = ESP_OK;

    ret = sendNibble(LCD_INIT_8BIT, false);
    if (ret == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(LCD_INIT_DELAY_LONG_MS));
        ret = sendNibble(LCD_INIT_8BIT, false);
        if (ret == ESP_OK) {
            esp_rom_delay_us(LCD_INIT_DELAY_SHORT_US);
            ret = sendNibble(LCD_INIT_8BIT, false);
            if (ret == ESP_OK) {
                ret = sendNibble(LCD_INIT_4BIT, false);
            }
        }
    }

    return ret;
}

// 4-bit mode with 2 lines, display cleared, cursor moves right, display on //
esp_err_t LcdI2c::setupDisplay() {

    esp_err_t ret = ESP_OK;

    ret = command(LCD_CMD_FUNCTION_SET);
    if (ret == ESP_OK) {
        ret = command(LCD_CMD_DISPLAY_OFF);
        if (ret == ESP_OK) {
            ret = clear();
            if (ret == ESP_OK) {
                ret = command(LCD_CMD_ENTRY_MODE);
                if (ret == ESP_OK) {
                    ret = command(LCD_CMD_DISPLAY_ON);
                }
            }
        }
    }

    return ret;
}

esp_err_t LcdI2c::initDisplay() {

    esp_err_t ret = ESP_OK;

    // The display needs time to power up //
    vTaskDelay(pdMS_TO_TICKS(LCD_POWER_ON_DELAY_MS));

    ret = wakeUp();
    if (ret == ESP_OK) {
        ret = setupDisplay();
    }

    return ret;
}

esp_err_t LcdI2c::init(i2c_port_t port, uint8_t address, gpio_num_t sdaPin, gpio_num_t sclPin) {

    esp_err_t ret = ESP_OK;

    port_ = port;
    addr_ = address;

    ret = initBus(sdaPin, sclPin);
    if (ret == ESP_OK) {
        ret = initDisplay();
    }

    return ret;
}

esp_err_t LcdI2c::clear() {

    esp_err_t ret = ESP_OK;

    ret = command(LCD_CMD_CLEAR);
    if (ret == ESP_OK) {
        // Clear takes longer than the other commands //
        vTaskDelay(pdMS_TO_TICKS(LCD_CLEAR_DELAY_MS));
    }

    return ret;
}

// Command = SET_DDRAM flag (bit 7) + address, address = row start + column //
esp_err_t LcdI2c::setCursor(uint8_t col, uint8_t row) {

    esp_err_t ret = ESP_ERR_INVALID_ARG;
    uint8_t address = 0;

    if ((col < LCD_COLS) && (row < LCD_ROWS)) {
        address = (uint8_t)(col + ROW_OFFSETS[row]);
        ret = command((uint8_t)(LCD_CMD_SET_DDRAM | address));
    }

    return ret;
}

esp_err_t LcdI2c::print(const char *pText) {

    esp_err_t ret = ESP_OK;
    const char *pChar = pText;

    if (pText == nullptr) {
        ret = ESP_ERR_INVALID_ARG;
    } else {
        while ((*pChar != '\0') && (ret == ESP_OK)) {
            ret = writeData((uint8_t) *pChar);
            pChar++;
        }
    }

    return ret;
}

esp_err_t LcdI2c::printAt(uint8_t col, uint8_t row, const char *pText) {

    esp_err_t ret = ESP_OK;

    ret = setCursor(col, row);
    if (ret == ESP_OK) {
        ret = print(pText);
    }

    return ret;
}

// Pads the text with spaces to the full row, so no old characters stay on the display //
esp_err_t LcdI2c::printPadded(uint8_t row, const char *pContent) {

    esp_err_t ret = ESP_OK;
    char buf[LCD_COLS + 1];
    int written = 0;

    written = std::snprintf(buf, sizeof(buf), "%-*s", LCD_COLS, pContent);
    if ((written < 0) || (written >= (int) sizeof(buf))) {
        ret = ESP_ERR_INVALID_SIZE;
    } else {
        ret = printAt(0, row, buf);
    }

    return ret;
}

esp_err_t LcdI2c::writeBootScreen() {

    esp_err_t ret = ESP_OK;

    ret = clear();
    if (ret == ESP_OK) {
        ret = printAt(6, 0, "Smart");
        if (ret == ESP_OK) {
            ret = printAt(4, 1, "Incubator");
        }
    }

    return ret;
}

esp_err_t LcdI2c::writeSensorFault() {

    esp_err_t ret = ESP_OK;

    ret = clear();
    if (ret == ESP_OK) {
        ret = printAt(0, 0, "Sensor Error!");
    }

    return ret;
}

esp_err_t LcdI2c::writeTemperature(float temperature) {

    esp_err_t ret = ESP_OK;
    char content[LCD_COLS + 1];
    int written = 0;

    written = std::snprintf(content, sizeof(content), "Temp: %.1f" LCD_SYMBOL_DEGREE "C", temperature);
    if ((written < 0) || (written >= (int) sizeof(content))) {
        ret = ESP_ERR_INVALID_SIZE;
    } else {
        ret = printPadded(0, content);
    }

    return ret;
}

esp_err_t LcdI2c::writeHumidity(float humidity) {

    esp_err_t ret = ESP_OK;
    char content[LCD_COLS + 1];
    int written = 0;

    written = std::snprintf(content, sizeof(content), "Hum: %.1f%%", humidity);
    if ((written < 0) || (written >= (int) sizeof(content))) {
        ret = ESP_ERR_INVALID_SIZE;
    } else {
        ret = printPadded(1, content);
    }

    return ret;
}
