#include "control_task.h"
#include "incubator_config.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "control_task";

const char *ControlTask::peripheralName(PeripheralId id) {

    const char *pName = "unknown";

    switch (id) {
        case PeripheralId::Heater: pName = PERIPHERAL_NAME_HEATER; break;
        case PeripheralId::Cooler: pName = PERIPHERAL_NAME_COOLER; break;
        case PeripheralId::Alarm:  pName = PERIPHERAL_NAME_ALARM;  break;
        case PeripheralId::Motor:  pName = PERIPHERAL_NAME_MOTOR;  break;
        default: break;
    }

    return pName;
}

GpioActuator *ControlTask::actuatorFor(PeripheralId id) {

    GpioActuator *pActuator = nullptr;

    switch (id) {
        case PeripheralId::Heater: pActuator = &heater_; break;
        case PeripheralId::Cooler: pActuator = &cooler_; break;
        case PeripheralId::Alarm:  pActuator = &alarm_;  break;
        default: break;
    }

    return pActuator;
}

esp_err_t ControlTask::showReading(float temperature, float humidity) {

    esp_err_t ret = ESP_OK;

    ret = lcd_.writeTemperature(temperature);
    if (ret == ESP_OK) {
        ret = lcd_.writeHumidity(humidity);
    }

    return ret;
}

esp_err_t ControlTask::refreshLcd() {

    esp_err_t ret = ESP_OK;
    float temperature = 0.0f;
    float humidity = 0.0f;
    bool valid = false;

    vTaskDelay(pdMS_TO_TICKS(LCD_RELAY_SETTLE_MS));

    ret = lcd_.init(LCD_I2C_PORT, LCD_I2C_ADDR, LCD_I2C_SDA_GPIO, LCD_I2C_SCL_GPIO);
    if (ret == ESP_OK) {
        pState_->getSensor(temperature, humidity, valid);
        if (valid) {
            ret = showReading(temperature, humidity);
        } else {
            ret = lcd_.writeSensorFault();
        }
    }

    return ret;
}

esp_err_t ControlTask::applyActuator(PeripheralId id, bool on) {

    esp_err_t ret = ESP_OK;
    esp_err_t lcdRet = ESP_OK;
    GpioActuator *pActuator = nullptr;

    pActuator = actuatorFor(id);
    if (pActuator == nullptr) {
        ret = ESP_ERR_INVALID_ARG;
    } else if (pState_->getActuator(id) != on) {
        ret = pActuator->set(on);
        if (ret == ESP_OK) {
            pState_->setActuator(id, on);
            pMqtt_->publishPeripheralState(peripheralName(id), on);

            lcdRet = refreshLcd();
            if (lcdRet != ESP_OK) {
                ESP_LOGW(TAG, "LCD refresh failed: %s", esp_err_to_name(lcdRet));
            }
        } else {
            ESP_LOGE(TAG, "Writing the \"%s\" pin failed: %s", peripheralName(id), esp_err_to_name(ret));
        }
    }

    return ret;
}

esp_err_t ControlTask::applyOutputs(bool heaterOn, bool coolerOn, bool alarmOn) {

    esp_err_t ret = ESP_OK;
    esp_err_t heaterRet = ESP_OK;
    esp_err_t coolerRet = ESP_OK;
    esp_err_t alarmRet = ESP_OK;

    heaterRet = applyActuator(PeripheralId::Heater, heaterOn);
    coolerRet = applyActuator(PeripheralId::Cooler, coolerOn);
    alarmRet = applyActuator(PeripheralId::Alarm, alarmOn);

    if (heaterRet != ESP_OK) {
        ret = heaterRet;
    }
    if (coolerRet != ESP_OK) {
        ret = coolerRet;
    }
    if (alarmRet != ESP_OK) {
        ret = alarmRet;
    }

    return ret;
}

esp_err_t ControlTask::applyAutoControl(float temperature) {

    esp_err_t ret = ESP_OK;
    float low = 0.0f;
    float high = 0.0f;
    bool heaterOn = false;
    bool coolerOn = false;
    bool alarmOn = false;

    low = pState_->getTempLow();
    high = pState_->getTempHigh();

    if (temperature < low) {
        heaterOn = true;
        alarmOn = true;
    } else if (temperature > high) {
        coolerOn = true;
        alarmOn = true;
    }

    ret = applyOutputs(heaterOn, coolerOn, alarmOn);

    return ret;
}

esp_err_t ControlTask::handleSensorReading(float temperature, float humidity, bool valid) {

    esp_err_t ret = ESP_OK;
    esp_err_t showRet = ESP_OK;
    esp_err_t controlRet = ESP_OK;

    if (valid) {
        consecutiveSensorFailures_ = 0;
        pState_->setSensor(temperature, humidity, true);
        showRet = showReading(temperature, humidity);

        if (pState_->getMode() == IncubatorMode::Auto) {
            controlRet = applyAutoControl(temperature);
        }

        if (controlRet != ESP_OK) {
            ret = controlRet;
        } else {
            ret = showRet;
        }
    } else {
        consecutiveSensorFailures_++;

        if (consecutiveSensorFailures_ >= SENSOR_FAULT_THRESHOLD) {
            pState_->setSensor(temperature, humidity, false);

            if (consecutiveSensorFailures_ == SENSOR_FAULT_THRESHOLD) {
                ESP_LOGE(TAG, "Sensor fault: %d reads in a row failed", consecutiveSensorFailures_);
            }

            if (pState_->getMode() == IncubatorMode::Auto) {
                controlRet = applyOutputs(false, false, true);
            }

            showRet = lcd_.writeSensorFault();

            if (controlRet != ESP_OK) {
                ret = controlRet;
            } else {
                ret = showRet;
            }
        }
    }

    return ret;
}

esp_err_t ControlTask::handleModeSet(IncubatorMode mode) {

    esp_err_t ret = ESP_OK;

    if (pState_->getMode() != mode) {
        pState_->setMode(mode);
        pMqtt_->publishModeState(mode);

        if (mode == IncubatorMode::Auto) {
            ESP_LOGI(TAG, "Mode switched to auto");
        } else {
            ESP_LOGI(TAG, "Mode switched to manual");
            ret = applyOutputs(false, false, false);
        }
    }

    return ret;
}

esp_err_t ControlTask::handleActuatorSet(PeripheralId peripheral, bool on) {

    esp_err_t ret = ESP_OK;
    MotorCmd cmd{MotorCmdType::ManualOff};

    if (peripheral == PeripheralId::Motor) {
        if (on) {
            cmd.type = MotorCmdType::ManualOn;
        }

        if (xQueueSend(motorQueue_, &cmd, pdMS_TO_TICKS(QUEUE_SEND_TIMEOUT_MS)) != pdTRUE) {
            ESP_LOGW(TAG, "motor queue full, dropped manual command");
            ret = ESP_ERR_TIMEOUT;
        }
    } else if (pState_->getMode() != IncubatorMode::Manual) {
        ESP_LOGW(TAG, "Ignoring \"%s\" command - not in MANUAL mode", peripheralName(peripheral));
        ret = ESP_ERR_INVALID_STATE;
    } else {
        ret = applyActuator(peripheral, on);
    }

    if (ret != ESP_OK) {
        pMqtt_->publishPeripheralState(peripheralName(peripheral), pState_->getActuator(peripheral));
    }

    return ret;
}

esp_err_t ControlTask::handleTempLowSet(float value) {

    esp_err_t ret = ESP_OK;

    if (value >= pState_->getTempHigh()) {
        ESP_LOGW(TAG, "Rejecting temp_low=%.1f - not below current temp_high", value);
        pMqtt_->publishPeripheralValue(PERIPHERAL_NAME_TEMP_LOW, pState_->getTempLow());
        ret = ESP_ERR_INVALID_ARG;
    } else {
        pState_->setTempLow(value);
        pMqtt_->publishPeripheralValue(PERIPHERAL_NAME_TEMP_LOW, value);
        ESP_LOGI(TAG, "temp_low set to %.1f", value);
    }

    return ret;
}

esp_err_t ControlTask::handleTempHighSet(float value) {

    esp_err_t ret = ESP_OK;

    if (value <= pState_->getTempLow()) {
        ESP_LOGW(TAG, "Rejecting temp_high=%.1f - not above current temp_low", value);
        pMqtt_->publishPeripheralValue(PERIPHERAL_NAME_TEMP_HIGH, pState_->getTempHigh());
        ret = ESP_ERR_INVALID_ARG;
    } else {
        pState_->setTempHigh(value);
        pMqtt_->publishPeripheralValue(PERIPHERAL_NAME_TEMP_HIGH, value);
        ESP_LOGI(TAG, "temp_high set to %.1f", value);
    }

    return ret;
}

void ControlTask::eggTurnTimerTrampoline(TimerHandle_t timer) {

    ControlTask *pTask = nullptr;

    pTask = static_cast<ControlTask *>(pvTimerGetTimerID(timer));
    pTask->onEggTurnTimer();
}

void ControlTask::onEggTurnTimer() {

    MotorCmd cmd{MotorCmdType::AutoTurn180};

    if (pState_->getMode() == IncubatorMode::Auto) {
        if (xQueueSend(motorQueue_, &cmd, 0) != pdTRUE) {
            ESP_LOGW(TAG, "motor queue full, skipped the egg turn");
        }
    }
}

esp_err_t ControlTask::initActuators() {

    esp_err_t ret = ESP_OK;
    esp_err_t heaterRet = ESP_OK;
    esp_err_t coolerRet = ESP_OK;
    esp_err_t alarmRet = ESP_OK;

    heaterRet = heater_.init(HEATER_RELAY_GPIO);
    coolerRet = cooler_.init(COOLER_GPIO);
    alarmRet = alarm_.init(ALARM_GPIO);

    if (heaterRet != ESP_OK) {
        ESP_LOGE(TAG, "Heater init failed: %s", esp_err_to_name(heaterRet));
        ret = heaterRet;
    }
    if (coolerRet != ESP_OK) {
        ESP_LOGE(TAG, "Cooler init failed: %s", esp_err_to_name(coolerRet));
        ret = coolerRet;
    }
    if (alarmRet != ESP_OK) {
        ESP_LOGE(TAG, "Alarm init failed: %s", esp_err_to_name(alarmRet));
        ret = alarmRet;
    }

    return ret;
}

esp_err_t ControlTask::showBootScreen() {

    esp_err_t ret = ESP_OK;

    ret = lcd_.init(LCD_I2C_PORT, LCD_I2C_ADDR, LCD_I2C_SDA_GPIO, LCD_I2C_SCL_GPIO);
    if (ret == ESP_OK) {
        ret = lcd_.writeBootScreen();
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(LCD_BOOT_SCREEN_MS));
            ret = lcd_.clear();
        }
    }

    return ret;
}

esp_err_t ControlTask::startEggTimer() {

    esp_err_t ret = ESP_OK;

    eggTurnTimer_ = xTimerCreate("egg_turn", pdMS_TO_TICKS(EGG_TURN_INTERVAL_MS),
                                 pdTRUE, this, &ControlTask::eggTurnTimerTrampoline);
    if (eggTurnTimer_ == nullptr) {
        ret = ESP_ERR_NO_MEM;
    } else {
        if (xTimerStart(eggTurnTimer_, 0) != pdPASS) {
            ret = ESP_FAIL;
        }
    }

    return ret;
}

void ControlTask::taskEntry(void *pvParameters) {

    ControlTask *pTask = nullptr;

    pTask = static_cast<ControlTask *>(pvParameters);
    pTask->run();
}

void ControlTask::run() {

    esp_err_t ret = ESP_OK;
    ControlEvent evt{};

    ret = initActuators();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Actuator init failed: %s", esp_err_to_name(ret));
    }

    ret = showBootScreen();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD start failed: %s", esp_err_to_name(ret));
    }

    ret = startEggTimer();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Egg turn timer failed: %s", esp_err_to_name(ret));
    }

    for (;;) {
        if (xQueueReceive(controlQueue_, &evt, portMAX_DELAY) == pdTRUE) {
            ret = ESP_OK;

            switch (evt.type) {
                case ControlEventType::SensorReading:
                    ret = handleSensorReading(evt.data.sensor.temperature, evt.data.sensor.humidity,
                                              evt.data.sensor.valid);
                    break;
                case ControlEventType::ModeSet:
                    ret = handleModeSet(evt.data.mode.mode);
                    break;
                case ControlEventType::ActuatorSet:
                    ret = handleActuatorSet(evt.data.actuator.peripheral, evt.data.actuator.on);
                    break;
                case ControlEventType::TempLowSet:
                    ret = handleTempLowSet(evt.data.tempThreshold.value);
                    break;
                case ControlEventType::TempHighSet:
                    ret = handleTempHighSet(evt.data.tempThreshold.value);
                    break;
            }

            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Event %d failed: %s", static_cast<int>(evt.type), esp_err_to_name(ret));
            }
        }
    }
}

esp_err_t ControlTask::start(QueueHandle_t controlQueue, QueueHandle_t motorQueue,
                             IncubatorState& rState, MqttLink& rMqtt) {

    esp_err_t ret = ESP_OK;
    BaseType_t created = pdFAIL;

    controlQueue_ = controlQueue;
    motorQueue_ = motorQueue;
    pState_ = &rState;
    pMqtt_ = &rMqtt;

    created = xTaskCreate(&ControlTask::taskEntry, "control_task", CONTROL_TASK_STACK_BYTES,
                          this, TASK_PRIORITY, nullptr);
    if (created != pdPASS) {
        ret = ESP_ERR_NO_MEM;
    }

    return ret;
}
