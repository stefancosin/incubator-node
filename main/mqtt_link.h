#ifndef MQTT_LINK_H
#define MQTT_LINK_H

#include "esp_err.h"
#include "esp_event.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "incubator_events.h"
#include "incubator_state.h"

#define MQTT_MAX_TOPIC_LEN          128
#define MQTT_MAX_PAYLOAD_LEN        32
#define MQTT_MAX_SEGMENTS           8

#define MQTT_COMMAND_SEGMENTS       4
#define MQTT_SEGMENT_INDEX_ROOT     0
#define MQTT_SEGMENT_INDEX_GROUP    1
#define MQTT_SEGMENT_INDEX_NAME     2
#define MQTT_SEGMENT_INDEX_ACTION   3

#define MQTT_OUT_TOPIC_LEN          64
#define MQTT_OUT_PAYLOAD_LEN        16
#define MQTT_QOS                    1
#define MQTT_RETAIN_OFF             0
#define MQTT_RETAIN_ON              1
#define MQTT_PUBLISH_LENGTH_AUTO    0

#define MQTT_WATCHDOG_NAME          "broker_watchdog"

class MqttLink {
public:
    using UnreachableCallback = void (*)(void *pArg);
    esp_err_t start(QueueHandle_t controlQueue, IncubatorState &rState,
                    UnreachableCallback onUnreachable = nullptr, void *pCallbackArg = nullptr);
    void publishSensor(const char *pName, float value);
    void publishPeripheralState(const char *pName, bool on);
    void publishModeState(IncubatorMode mode);
    void publishPeripheralValue(const char *pName, float value);

private:
    esp_mqtt_client_handle_t client_ = nullptr;
    QueueHandle_t controlQueue_ = nullptr;
    IncubatorState *pState_ = nullptr;
    esp_timer_handle_t watchdog_ = nullptr;
    UnreachableCallback onUnreachable_ = nullptr;
    void *pCallbackArg_ = nullptr;

    esp_err_t armWatchdog();
    esp_err_t disarmWatchdog();
    static void watchdogTrampoline(void *pArg);
    void onWatchdogFired();
    esp_err_t createWatchdog();
    esp_err_t createClient();
    static void eventHandlerTrampoline(void *pHandlerArgs, esp_event_base_t base,
                                       int32_t eventId, void *pEventData);
    void handleEvent(int32_t eventId, void *pEventData);
    void onConnected();
    void onDisconnected();
    esp_err_t subscribeCommands();
    void handleIncomingMessage(const char *pTopic, int topicLen, const char *pData, int dataLen);
    esp_err_t sendCommand(const ControlEvent &rEvt);
    void publishAllStates();
    esp_err_t publish(const char *pTopic, const char *pPayload, int retain);
    void publishTo(const char *pPrefix, const char *pName, const char *pSuffix, const char *pPayload,
                   int retain);
    void publishValue(const char *pPrefix, const char *pName, const char *pSuffix, float value,
                      int retain);
};

#endif /* MQTT_LINK_H */
