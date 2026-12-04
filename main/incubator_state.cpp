#include "incubator_state.h"

esp_err_t IncubatorState::init() {

    esp_err_t ret = ESP_OK;

    mutex_ = xSemaphoreCreateMutex();
    if (mutex_ == nullptr) {
        ret = ESP_ERR_NO_MEM;
    }

    return ret;
}

IncubatorMode IncubatorState::getMode() {

    IncubatorMode mode = IncubatorMode::Auto;

    xSemaphoreTake(mutex_, portMAX_DELAY);
    mode = mode_;
    xSemaphoreGive(mutex_);

    return mode;
}

void IncubatorState::setMode(IncubatorMode mode) {

    xSemaphoreTake(mutex_, portMAX_DELAY);
    mode_ = mode;
    xSemaphoreGive(mutex_);
}

void IncubatorState::setSensor(float temperature, float humidity, bool valid) {

    xSemaphoreTake(mutex_, portMAX_DELAY);
    temperature_ = temperature;
    humidity_ = humidity;
    sensorValid_ = valid;
    xSemaphoreGive(mutex_);
}

void IncubatorState::getSensor(float& rOutTemperature, float& rOutHumidity, bool& rOutValid) {

    xSemaphoreTake(mutex_, portMAX_DELAY);
    rOutTemperature = temperature_;
    rOutHumidity = humidity_;
    rOutValid = sensorValid_;
    xSemaphoreGive(mutex_);
}

bool IncubatorState::setActuator(PeripheralId peripheral, bool on) {

    size_t index = 0;
    bool changed = false;

    index = static_cast<size_t>(peripheral);

    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (actuatorOn_[index] != on) {
        actuatorOn_[index] = on;
        changed = true;
    }
    xSemaphoreGive(mutex_);

    return changed;
}

bool IncubatorState::getActuator(PeripheralId peripheral) {

    size_t index = 0;
    bool on = false;

    index = static_cast<size_t>(peripheral);

    xSemaphoreTake(mutex_, portMAX_DELAY);
    on = actuatorOn_[index];
    xSemaphoreGive(mutex_);

    return on;
}

float IncubatorState::getTempLow() {

    float value = 0.0f;

    xSemaphoreTake(mutex_, portMAX_DELAY);
    value = tempLow_;
    xSemaphoreGive(mutex_);

    return value;
}

void IncubatorState::setTempLow(float value) {

    xSemaphoreTake(mutex_, portMAX_DELAY);
    tempLow_ = value;
    xSemaphoreGive(mutex_);
}

float IncubatorState::getTempHigh() {

    float value = 0.0f;

    xSemaphoreTake(mutex_, portMAX_DELAY);
    value = tempHigh_;
    xSemaphoreGive(mutex_);

    return value;
}

void IncubatorState::setTempHigh(float value) {

    xSemaphoreTake(mutex_, portMAX_DELAY);
    tempHigh_ = value;
    xSemaphoreGive(mutex_);
}
