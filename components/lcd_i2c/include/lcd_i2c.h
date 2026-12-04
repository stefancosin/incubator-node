#ifndef LCD_I2C_H
#define LCD_I2C_H

#include <cstdint>
#include "esp_err.h"
#include "driver/i2c.h"

#define LCD_BIT_RS                  0x01
#define LCD_BIT_ENABLE              0x04
#define LCD_BIT_BACKLIGHT           0x08
#define LCD_DATA_MASK               0xF0

#define LCD_CMD_CLEAR               0x01
#define LCD_CMD_ENTRY_MODE          0x06
#define LCD_CMD_DISPLAY_OFF         0x08
#define LCD_CMD_DISPLAY_ON          0x0C
#define LCD_CMD_FUNCTION_SET        0x28
#define LCD_CMD_SET_DDRAM           0x80

#define LCD_INIT_8BIT               0x30
#define LCD_INIT_4BIT               0x20

#define LCD_COLS                    16
#define LCD_ROWS                    2
#define LCD_ROW0_OFFSET             0x00
#define LCD_ROW1_OFFSET             0x40

#define LCD_SYMBOL_DEGREE           "\xDF"

#define LCD_I2C_CLOCK_HZ            100000
#define LCD_I2C_TIMEOUT_MS          100

#define LCD_RECOVERY_CLOCKS         9
#define LCD_RECOVERY_DELAY_US       5

#define LCD_POWER_ON_DELAY_MS       50
#define LCD_INIT_DELAY_LONG_MS      5
#define LCD_INIT_DELAY_SHORT_US     150
#define LCD_CLEAR_DELAY_MS          2
#define LCD_ENABLE_PULSE_US         1
#define LCD_COMMAND_DELAY_US        50

class LcdI2c {
public:

    esp_err_t init(i2c_port_t port, uint8_t address, gpio_num_t sdaPin, gpio_num_t sclPin);
    esp_err_t clear();
    esp_err_t setCursor(uint8_t col, uint8_t row);
    esp_err_t print(const char *pText);
    esp_err_t writeBootScreen();
    esp_err_t writeSensorFault();
    esp_err_t writeTemperature(float temperature);
    esp_err_t writeHumidity(float humidity);

private:
    i2c_port_t port_ = I2C_NUM_0;
    uint8_t addr_ = 0;
    bool driverInstalled_ = false;

    esp_err_t i2cWriteByte(uint8_t data);
    esp_err_t pulseEnable(uint8_t data);
    esp_err_t sendNibble(uint8_t nibble, bool isData);
    esp_err_t sendByte(uint8_t value, bool isData);
    esp_err_t command(uint8_t cmd);
    esp_err_t writeData(uint8_t value);
    esp_err_t installDriver(gpio_num_t sdaPin, gpio_num_t sclPin);
    esp_err_t initBus(gpio_num_t sdaPin, gpio_num_t sclPin);
    esp_err_t wakeUp();
    esp_err_t setupDisplay();
    esp_err_t initDisplay();
    esp_err_t printAt(uint8_t col, uint8_t row, const char *pText);
    esp_err_t printPadded(uint8_t row, const char *pContent);
};

#endif /* LCD_I2C_H */
