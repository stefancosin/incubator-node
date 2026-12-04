#ifndef STEPPER_28BYJ48_H
#define STEPPER_28BYJ48_H

#include "esp_err.h"
#include "driver/gpio.h"

// Number of coils (IN1..IN4) and of half-steps in one full cycle of the sequence //
#define STEPPER_COILS       4
#define STEPPER_PHASES      8

class Stepper28BYJ48 {
public:
    esp_err_t init(gpio_num_t in1, gpio_num_t in2, gpio_num_t in3, gpio_num_t in4);
    esp_err_t step(bool forward);
    esp_err_t stop();

private:
    gpio_num_t pins_[STEPPER_COILS] = {GPIO_NUM_NC, GPIO_NUM_NC, GPIO_NUM_NC, GPIO_NUM_NC};
    int stepIndex_ = 0;
    esp_err_t writeCoils(const uint8_t *pLevels);
};

#endif /* STEPPER_28BYJ48_H */
