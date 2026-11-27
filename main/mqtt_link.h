#ifndef MQTT_LINK_H
#define MQTT_LINK_H

#include "esp_err.h"
#include "esp_event.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "incubator_events.h"

class MqttLink {
public:
    /// Called when the broker has been unreachable for BROKER_UNREACHABLE_MS
    /// (and again every BROKER_UNREACHABLE_MS while it stays that way).
    /// Runs on the esp_timer task, so it must be short and non-blocking.
    using UnreachableCallback = void (*)(void *pArg);

    /// Connects to the broker (see CONFIG_INCUBATOR_MQTT_BROKER_URI) and
    /// subscribes to incubator/peripherals/+/set. Every recognized
    /// incoming command is translated into a ControlEvent and pushed onto
    /// controlQueue for ControlTask to process - this is the only thing
    /// the MQTT event handler does, so ControlTask remains the sole place
    /// actuator/mode decisions are made.
    ///
    /// onUnreachable (optional) lets a higher layer react to a broker that
    /// can't be reached even though the network link may look fine - this
    /// class doesn't know what to do about it (see main.cpp), only that
    /// it's been too long.
    esp_err_t start(QueueHandle_t controlQueue, UnreachableCallback onUnreachable = nullptr,
                    void *pCallbackArg = nullptr);

    void publishSensor(const char *pName, float value);
    void publishPeripheralState(const char *pName, bool on);
    void publishModeState(IncubatorMode mode);
    void publishPeripheralValue(const char *pName, float value);

private:
    esp_mqtt_client_handle_t client_ = nullptr;
    QueueHandle_t controlQueue_ = nullptr;
    esp_timer_handle_t watchdog_ = nullptr;
    UnreachableCallback onUnreachable_ = nullptr;
    void *pCallbackArg_ = nullptr;

    void armWatchdog();
    void disarmWatchdog();
    static void watchdogTrampoline(void *pArg);
    void onWatchdogFired();

    void publish(const char *pTopic, const char *pPayload);
    void handleIncomingMessage(const char *pTopic, int topicLen, const char *pData, int dataLen);

    static void eventHandlerTrampoline(void *pHandlerArgs, esp_event_base_t base,
                                        int32_t eventId, void *pEventData);
    void handleEvent(int32_t eventId, void *pEventData);
};

#endif /* MQTT_LINK_H */
