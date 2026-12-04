#ifndef INCUBATOR_STATE_H
#define INCUBATOR_STATE_H

#include <cstddef>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "incubator_events.h"
#include "incubator_config.h"

class IncubatorState {
public:
    esp_err_t init();

    IncubatorMode getMode();
    void setMode(IncubatorMode mode);

    void setSensor(float temperature, float humidity, bool valid);
    void getSensor(float& rOutTemperature, float& rOutHumidity, bool& rOutValid);

    bool setActuator(PeripheralId peripheral, bool on);
    bool getActuator(PeripheralId peripheral);
    float getTempLow();
    void setTempLow(float value);
    float getTempHigh();
    void setTempHigh(float value);

private:
    SemaphoreHandle_t mutex_ = nullptr;
    IncubatorMode mode_ = IncubatorMode::Auto;
    float temperature_ = 0.0f;
    float humidity_ = 0.0f;
    bool sensorValid_ = false;
    bool actuatorOn_[static_cast<size_t>(PeripheralId::Count)] = {};
    float tempLow_ = TEMP_LOW_C;
    float tempHigh_ = TEMP_HIGH_C;
};

#endif /* INCUBATOR_STATE_H */
