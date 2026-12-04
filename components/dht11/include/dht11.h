#ifndef DHT11_H
#define DHT11_H

#include "esp_err.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"

#define DHT11_EDGE_TIMEOUT_US       100
#define DHT11_START_SIGNAL_MS       20
#define DHT11_RELEASE_DELAY_US      30
#define DHT11_BIT_ONE_MIN_US        40
#define DHT11_FRAME_BITS            40
#define DHT11_FRAME_BYTES           5

class Dht11 {
public:
    esp_err_t init(gpio_num_t pin);
    esp_err_t read(float& rOutHumidity, float& rOutTemperature);

private:
    gpio_num_t pin_ = GPIO_NUM_NC;
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;

    esp_err_t waitForLevel(int level, int timeoutUs);
    esp_err_t readBit(uint8_t& rOutBit);
    esp_err_t waitForResponse();
    esp_err_t readBits(uint8_t *pData);
    esp_err_t receiveFrame(uint8_t *pData);
    esp_err_t releaseLine();
    esp_err_t readFrame(uint8_t *pData);
};

#endif /* DHT11_H */
