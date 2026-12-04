#include "motor_task.h"
#include "incubator_config.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "motor_task";

void MotorTask::publishMotorState(bool on) {

    if (pState_->setActuator(PeripheralId::Motor, on)) {
        pMqtt_->publishPeripheralState(PERIPHERAL_NAME_MOTOR, on);
    }
}

bool MotorTask::manualOffReceived() {

    MotorCmd cmd;
    bool received = false;

    if (xQueueReceive(motorQueue_, &cmd, 0) == pdTRUE) {
        if (cmd.type == MotorCmdType::ManualOff) {
            received = true;
        }
    }

    return received;
}

esp_err_t MotorTask::runAutoTurn180() {

    esp_err_t ret = ESP_OK;
    esp_err_t stopRet = ESP_OK;
    bool running = true;

    publishMotorState(true);

    for (int i = 0; (i < STEPPER_STEPS_180_DEG) && running; i++) {
        ret = motor_.step(turnForward_);
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(STEPPER_STEP_DELAY_MS));
            if (manualOffReceived()) {
                running = false;
            }
        } else {
            running = false;
        }
    }

    stopRet = motor_.stop();
    if (ret == ESP_OK) {
        ret = stopRet;
    }

    turnForward_ = !turnForward_;

    publishMotorState(false);

    return ret;
}

esp_err_t MotorTask::runManual() {

    esp_err_t ret = ESP_OK;
    esp_err_t stopRet = ESP_OK;
    bool running = true;

    publishMotorState(true);

    while (running) {
        ret = motor_.step(true);
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(STEPPER_STEP_DELAY_MS));
            if (manualOffReceived()) {
                running = false;
            }
        } else {
            running = false;
        }
    }

    stopRet = motor_.stop();
    if (ret == ESP_OK) {
        ret = stopRet;
    }

    publishMotorState(false);

    return ret;
}

void MotorTask::taskEntry(void *pvParameters) {

    MotorTask *pTask = nullptr;

    pTask = static_cast<MotorTask *>(pvParameters);
    pTask->run();
}

void MotorTask::run() {

    esp_err_t ret = ESP_OK;
    MotorCmd cmd;

    ret = motor_.init(STEPPER_IN1_GPIO, STEPPER_IN2_GPIO, STEPPER_IN3_GPIO, STEPPER_IN4_GPIO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Stepper init failed: %s", esp_err_to_name(ret));
    }

    for (;;) {
        if (xQueueReceive(motorQueue_, &cmd, portMAX_DELAY) == pdTRUE) {
            ret = ESP_OK;

            switch (cmd.type) {
                case MotorCmdType::AutoTurn180:
                    ret = runAutoTurn180();
                    break;
                case MotorCmdType::ManualOn:
                    ret = runManual();
                    break;
                case MotorCmdType::ManualOff:
                    break;
            }

            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Motor movement failed: %s", esp_err_to_name(ret));
            }
        }
    }
}

esp_err_t MotorTask::start(QueueHandle_t motorQueue, IncubatorState& rState, MqttLink& rMqtt) {

    esp_err_t ret = ESP_OK;
    BaseType_t created = pdFAIL;

    motorQueue_ = motorQueue;
    pState_ = &rState;
    pMqtt_ = &rMqtt;

    created = xTaskCreate(&MotorTask::taskEntry, "motor_task", MOTOR_TASK_STACK_BYTES,
                          this, TASK_PRIORITY, nullptr);
    if (created != pdPASS) {
        ret = ESP_ERR_NO_MEM;
    }

    return ret;
}
