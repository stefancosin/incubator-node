#ifndef MOTOR_TASK_H
#define MOTOR_TASK_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "stepper_28byj48.h"
#include "incubator_state.h"
#include "mqtt_link.h"

class MotorTask {
public:
    esp_err_t start(QueueHandle_t motorQueue, IncubatorState& rState, MqttLink& rMqtt);

private:
    QueueHandle_t motorQueue_ = nullptr;
    IncubatorState *pState_ = nullptr;
    MqttLink *pMqtt_ = nullptr;
    Stepper28BYJ48 motor_;
    bool turnForward_ = true;

    static void taskEntry(void *pvParameters);
    void run();
    void publishMotorState(bool on);
    bool manualOffReceived();
    esp_err_t runAutoTurn180();
    esp_err_t runManual();
};

#endif /* MOTOR_TASK_H */
