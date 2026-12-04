#include "stepper_28byj48.h"

// Half-step sequence //
static const uint8_t HALF_STEP_SEQUENCE[STEPPER_PHASES][STEPPER_COILS] = {
    {1, 0, 0, 0},
    {1, 1, 0, 0},
    {0, 1, 0, 0},
    {0, 1, 1, 0},
    {0, 0, 1, 0},
    {0, 0, 1, 1},
    {0, 0, 0, 1},
    {1, 0, 0, 1},
};

static const uint8_t ALL_COILS_OFF[STEPPER_COILS] = {0, 0, 0, 0};

// Writes one level per coil, stops at the first GPIO error //
esp_err_t Stepper28BYJ48::writeCoils(const uint8_t *pLevels) {

    esp_err_t ret = ESP_OK;

    for (int i = 0; (i < STEPPER_COILS) && (ret == ESP_OK); i++) {
        ret = gpio_set_level(pins_[i], pLevels[i]);
    }

    return ret;
}

esp_err_t Stepper28BYJ48::init(gpio_num_t in1, gpio_num_t in2, gpio_num_t in3, gpio_num_t in4) {

    esp_err_t ret = ESP_OK;

    pins_[0] = in1;
    pins_[1] = in2;
    pins_[2] = in3;
    pins_[3] = in4;
    stepIndex_ = 0;

    for (int i = 0; (i < STEPPER_COILS) && (ret == ESP_OK); i++) {
        ret = gpio_reset_pin(pins_[i]);
        if (ret == ESP_OK) {
            ret = gpio_set_level(pins_[i], 0);
            if (ret == ESP_OK) {
                ret = gpio_set_direction(pins_[i], GPIO_MODE_OUTPUT);
            }
        }
    }

    return ret;
}

esp_err_t Stepper28BYJ48::step(bool forward) {

    esp_err_t ret = ESP_OK;
    int increment = 0;

    ret = writeCoils(HALF_STEP_SEQUENCE[stepIndex_]);

    // Going backwards is +7, which is the same as -1 modulo the 8 phases //
    if (forward) {
        increment = 1;
    } else {
        increment = STEPPER_PHASES - 1;
    }

    // Next phase, wraps around at both ends of the sequence //
    stepIndex_ = (stepIndex_ + increment) % STEPPER_PHASES;

    return ret;
}

esp_err_t Stepper28BYJ48::stop() {

    esp_err_t ret = ESP_OK;

    ret = writeCoils(ALL_COILS_OFF);

    return ret;
}
