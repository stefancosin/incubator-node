#ifndef CONTROL_TASK_H
#define CONTROL_TASK_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/timers.h"
#include "gpio_actuator.h"
#include "lcd_i2c.h"
#include "incubator_state.h"
#include "mqtt_link.h"

class ControlTask {
public:
    esp_err_t start(QueueHandle_t controlQueue, QueueHandle_t motorQueue,
                    IncubatorState& rState, MqttLink& rMqtt);

private:
    QueueHandle_t controlQueue_ = nullptr;
    QueueHandle_t motorQueue_ = nullptr;
    IncubatorState *pState_ = nullptr;
    MqttLink *pMqtt_ = nullptr;
    GpioActuator heater_;
    GpioActuator cooler_;
    GpioActuator alarm_;
    LcdI2c lcd_;
    TimerHandle_t eggTurnTimer_ = nullptr;
    int consecutiveSensorFailures_ = 0;

    static void taskEntry(void *pvParameters);
    void run();
    static void eggTurnTimerTrampoline(TimerHandle_t timer);
    void onEggTurnTimer();
    GpioActuator *actuatorFor(PeripheralId id);
    static const char *peripheralName(PeripheralId id);
    esp_err_t initActuators();
    esp_err_t showBootScreen();
    esp_err_t startEggTimer();
    esp_err_t showReading(float temperature, float humidity);
    esp_err_t refreshLcd();
    esp_err_t applyActuator(PeripheralId id, bool on);
    esp_err_t applyOutputs(bool heaterOn, bool coolerOn, bool alarmOn);
    esp_err_t applyAutoControl(float temperature);
    esp_err_t handleSensorReading(float temperature, float humidity, bool valid);
    esp_err_t handleModeSet(IncubatorMode mode);
    esp_err_t handleActuatorSet(PeripheralId peripheral, bool on);
    esp_err_t handleTempLowSet(float value);
    esp_err_t handleTempHighSet(float value);
};

#endif /* CONTROL_TASK_H */
