#include "dht11.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"

esp_err_t Dht11::init(gpio_num_t pin) {

    esp_err_t ret = ESP_OK;

    pin_ = pin;

    ret = gpio_reset_pin(pin_);
    if (ret == ESP_OK) {
        ret = gpio_set_pull_mode(pin_, GPIO_PULLUP_ONLY);
        if (ret == ESP_OK) {
            ret = releaseLine();
        }
    }

    return ret;
}

// Waits until the line has the given level, ESP_ERR_TIMEOUT if it does not within timeoutUs //
esp_err_t Dht11::waitForLevel(int level, int timeoutUs) {

    esp_err_t ret = ESP_OK;
    int elapsed = 0;

    while ((gpio_get_level(pin_) != level) && (ret == ESP_OK)) {
        if (elapsed >= timeoutUs) {
            ret = ESP_ERR_TIMEOUT;
        } else {
            esp_rom_delay_us(1);
            elapsed++;
        }
    }

    return ret;
}

// Reads one data bit: the length of the high pulse decides if it is a 0 or a 1 //
esp_err_t Dht11::readBit(uint8_t& rOutBit) {

    esp_err_t ret = ESP_OK;
    int64_t highStart = 0;
    int64_t highDurationUs = 0;

    ret = waitForLevel(1, DHT11_EDGE_TIMEOUT_US);
    if (ret == ESP_OK) {
        highStart = esp_timer_get_time();
        ret = waitForLevel(0, DHT11_EDGE_TIMEOUT_US);
        if (ret == ESP_OK) {
            highDurationUs = esp_timer_get_time() - highStart;
            if (highDurationUs > DHT11_BIT_ONE_MIN_US) {
                rOutBit = 1;
            } else {
                rOutBit = 0;
            }
        }
    }

    return ret;
}

// Sensor answer: 80 us low, 80 us high, then low again //
esp_err_t Dht11::waitForResponse() {

    esp_err_t ret = ESP_OK;

    ret = waitForLevel(0, DHT11_EDGE_TIMEOUT_US);
    if (ret == ESP_OK) {
        ret = waitForLevel(1, DHT11_EDGE_TIMEOUT_US);
        if (ret == ESP_OK) {
            ret = waitForLevel(0, DHT11_EDGE_TIMEOUT_US);
        }
    }

    return ret;
}

// Reads the 40 data bits into pData, most significant bit first //
esp_err_t Dht11::readBits(uint8_t *pData) {

    esp_err_t ret = ESP_OK;
    uint8_t bit = 0;

    for (int i = 0; (i < DHT11_FRAME_BITS) && (ret == ESP_OK); i++) {
        ret = readBit(bit);
        if (ret == ESP_OK) {
            pData[i / 8] = (uint8_t)((pData[i / 8] << 1) | bit);
        }
    }

    return ret;
}

// Release the line, then receive the answer and the data, runs with interrupts off (microsecond timing) //
esp_err_t Dht11::receiveFrame(uint8_t *pData) {

    esp_err_t ret = ESP_OK;

    ret = gpio_set_level(pin_, 1);
    if (ret == ESP_OK) {
        esp_rom_delay_us(DHT11_RELEASE_DELAY_US);
        ret = gpio_set_direction(pin_, GPIO_MODE_INPUT);
        if (ret == ESP_OK) {
            ret = waitForResponse();
            if (ret == ESP_OK) {
                ret = readBits(pData);
            }
        }
    }

    return ret;
}

// Idle state: open-drain output released, the pull-up holds the line high //
esp_err_t Dht11::releaseLine() {

    esp_err_t ret = ESP_OK;

    ret = gpio_set_direction(pin_, GPIO_MODE_INPUT_OUTPUT_OD);
    if (ret == ESP_OK) {
        ret = gpio_set_level(pin_, 1);
    }

    return ret;
}

// Start signal, then receive the frame with interrupts off, then put the line back to idle //
esp_err_t Dht11::readFrame(uint8_t *pData) {

    esp_err_t ret = ESP_OK;
    esp_err_t releaseRet = ESP_OK;

    ret = gpio_set_direction(pin_, GPIO_MODE_OUTPUT_OD);
    if (ret == ESP_OK) {
        ret = gpio_set_level(pin_, 0);
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(DHT11_START_SIGNAL_MS));

            // A task switch or interrupt in the middle would misread a bit //
            portENTER_CRITICAL(&mux_);
            ret = receiveFrame(pData);
            releaseRet = releaseLine();
            portEXIT_CRITICAL(&mux_);

            // The line must always be released, but the frame error is the one to report //
            if (ret == ESP_OK) {
                ret = releaseRet;
            }
        }
    }

    return ret;
}

esp_err_t Dht11::read(float& rOutHumidity, float& rOutTemperature) {

    uint8_t data[DHT11_FRAME_BYTES] = {};
    uint8_t checksum = 0;
    esp_err_t ret = ESP_OK;

    ret = readFrame(data);
    if (ret == ESP_OK) {
        checksum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
        if (checksum != data[4]) {
            ret = ESP_ERR_INVALID_CRC;
        } else {
            // Only the integer parts are used (bytes 0 and 2) //
            rOutHumidity = (float) data[0];
            rOutTemperature = (float) data[2];
        }
    }

    return ret;
}
