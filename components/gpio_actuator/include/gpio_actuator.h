#ifndef GPIO_ACTUATOR_H
#define GPIO_ACTUATOR_H

#include "esp_err.h"
#include "driver/gpio.h"

class GpioActuator {
public:
    esp_err_t init(gpio_num_t pin);
    esp_err_t set(bool on);

private:
    gpio_num_t pin_ = GPIO_NUM_NC;
};

#endif /* GPIO_ACTUATOR_H */
