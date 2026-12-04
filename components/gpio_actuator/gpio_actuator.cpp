#include "gpio_actuator.h"

esp_err_t GpioActuator::init(gpio_num_t pin) {

    esp_err_t ret = ESP_OK;

    pin_ = pin;

    ret = gpio_reset_pin(pin_);
    if (ret == ESP_OK) {
        ret = gpio_set_level(pin_, 0);
        if (ret == ESP_OK) {
            ret = gpio_set_direction(pin_, GPIO_MODE_OUTPUT);
        }
    }

    return ret;
}

esp_err_t GpioActuator::set(bool on) {

    esp_err_t ret = ESP_OK;
    int level = 0;

    if (on) {
        level = 1;
    }

    ret = gpio_set_level(pin_, level);

    return ret;
}
