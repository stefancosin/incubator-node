#include "mqtt_link.h"
#include "incubator_config.h"
#include "esp_log.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>

static const char *TAG = "mqtt_link";

struct ActuatorName {
    const char *pName;
    PeripheralId id;
};

static const ActuatorName kActuators[] = {
    {PERIPHERAL_NAME_HEATER, PeripheralId::Heater},
    {PERIPHERAL_NAME_COOLER, PeripheralId::Cooler},
    {PERIPHERAL_NAME_ALARM,  PeripheralId::Alarm},
    {PERIPHERAL_NAME_MOTOR,  PeripheralId::Motor},
};

static esp_err_t copyMessage(const char *pTopic, int topicLen, const char *pData, int dataLen,
                             char *pTopicBuf, char *pPayloadBuf) {

    esp_err_t ret = ESP_OK;

    if ((topicLen < 0) || (dataLen < 0) || (topicLen >= MQTT_MAX_TOPIC_LEN) || (dataLen >= MQTT_MAX_PAYLOAD_LEN)) {
        ESP_LOGW(TAG, "Incoming MQTT message too long, ignoring");
        ret = ESP_ERR_INVALID_SIZE;
    } else {
        std::memcpy(pTopicBuf, pTopic, topicLen);
        pTopicBuf[topicLen] = '\0';
        std::memcpy(pPayloadBuf, pData, dataLen);
        pPayloadBuf[dataLen] = '\0';
    }

    return ret;
}

static int splitTopic(char *pTopic, char **ppSegments) {

    int count = 0;
    char *pToken = nullptr;

    pToken = std::strtok(pTopic, "/");
    while ((pToken != nullptr) && (count < MQTT_MAX_SEGMENTS)) {
        ppSegments[count] = pToken;
        count++;
        pToken = std::strtok(nullptr, "/");
    }

    return count;
}

static esp_err_t checkCommandTopic(char **ppSegments, int count) {

    esp_err_t ret = ESP_OK;

    if ((count != MQTT_COMMAND_SEGMENTS)
        || (std::strcmp(ppSegments[MQTT_SEGMENT_INDEX_ROOT], MQTT_TOPIC_ROOT) != 0)
        || (std::strcmp(ppSegments[MQTT_SEGMENT_INDEX_GROUP], MQTT_SEGMENT_PERIPHERALS) != 0)
        || (std::strcmp(ppSegments[MQTT_SEGMENT_INDEX_ACTION], MQTT_SEGMENT_SET) != 0)) {
        ESP_LOGW(TAG, "Unrecognized topic (%d segments)", count);
        ret = ESP_ERR_INVALID_ARG;
    }

    return ret;
}

static esp_err_t parseMode(const char *pPayload, ControlEvent &rEvt) {

    esp_err_t ret = ESP_OK;

    if (std::strcmp(pPayload, MQTT_PAYLOAD_AUTO) == 0) {
        rEvt.type = ControlEventType::ModeSet;
        rEvt.data.mode.mode = IncubatorMode::Auto;
    } else if (std::strcmp(pPayload, MQTT_PAYLOAD_MANUAL) == 0) {
        rEvt.type = ControlEventType::ModeSet;
        rEvt.data.mode.mode = IncubatorMode::Manual;
    } else {
        ESP_LOGW(TAG, "Invalid mode payload \"%s\"", pPayload);
        ret = ESP_ERR_INVALID_ARG;
    }

    return ret;
}

static esp_err_t parseThreshold(const char *pName, const char *pPayload, ControlEvent &rEvt) {

    esp_err_t ret = ESP_OK;
    char *pEnd = nullptr;
    float value = 0.0f;

    value = std::strtof(pPayload, &pEnd);
    if ((pEnd == pPayload) || (*pEnd != '\0') || !std::isfinite(value)
        || (value < TEMP_THRESHOLD_MIN_C) || (value > TEMP_THRESHOLD_MAX_C)) {
        ESP_LOGW(TAG, "Invalid threshold payload \"%s\" for \"%s\"", pPayload, pName);
        ret = ESP_ERR_INVALID_ARG;
    } else {
        if (std::strcmp(pName, PERIPHERAL_NAME_TEMP_LOW) == 0) {
            rEvt.type = ControlEventType::TempLowSet;
        } else {
            rEvt.type = ControlEventType::TempHighSet;
        }
        rEvt.data.tempThreshold.value = value;
    }

    return ret;
}

static esp_err_t findActuator(const char *pName, PeripheralId &rId) {

    esp_err_t ret = ESP_ERR_NOT_FOUND;
    size_t count = sizeof(kActuators) / sizeof(kActuators[0]);

    for (size_t i = 0; (i < count) && (ret != ESP_OK); i++) {
        if (std::strcmp(pName, kActuators[i].pName) == 0) {
            rId = kActuators[i].id;
            ret = ESP_OK;
        }
    }

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Unknown peripheral \"%s\"", pName);
    }

    return ret;
}

static esp_err_t parseOnOff(const char *pPayload, bool &rOn) {

    esp_err_t ret = ESP_OK;

    if (std::strcmp(pPayload, MQTT_PAYLOAD_ON) == 0) {
        rOn = true;
    } else if (std::strcmp(pPayload, MQTT_PAYLOAD_OFF) == 0) {
        rOn = false;
    } else {
        ESP_LOGW(TAG, "Invalid actuator payload \"%s\"", pPayload);
        ret = ESP_ERR_INVALID_ARG;
    }

    return ret;
}

static esp_err_t parseActuator(const char *pName, const char *pPayload, ControlEvent &rEvt) {

    esp_err_t ret = ESP_OK;
    PeripheralId id = PeripheralId::Heater;
    bool on = false;

    ret = findActuator(pName, id);
    if (ret == ESP_OK) {
        ret = parseOnOff(pPayload, on);
        if (ret == ESP_OK) {
            rEvt.type = ControlEventType::ActuatorSet;
            rEvt.data.actuator.peripheral = id;
            rEvt.data.actuator.on = on;
        }
    }

    return ret;
}

static esp_err_t parseCommand(const char *pName, const char *pPayload, ControlEvent &rEvt) {

    esp_err_t ret = ESP_OK;

    if (std::strcmp(pName, PERIPHERAL_NAME_MODE) == 0) {
        ret = parseMode(pPayload, rEvt);
    } else if ((std::strcmp(pName, PERIPHERAL_NAME_TEMP_LOW) == 0)
               || (std::strcmp(pName, PERIPHERAL_NAME_TEMP_HIGH) == 0)) {
        ret = parseThreshold(pName, pPayload, rEvt);
    } else {
        ret = parseActuator(pName, pPayload, rEvt);
    }

    return ret;
}

static esp_err_t buildTopic(const char *pPrefix, const char *pName, const char *pSuffix,
                            char *pBuf, size_t size) {

    esp_err_t ret = ESP_OK;
    int written = 0;

    written = std::snprintf(pBuf, size, "%s%s%s", pPrefix, pName, pSuffix);
    if ((written < 0) || (static_cast<size_t>(written) >= size)) {
        ret = ESP_ERR_INVALID_SIZE;
    }

    return ret;
}

static esp_err_t formatValue(float value, char *pBuf, size_t size) {

    esp_err_t ret = ESP_OK;
    int written = 0;

    written = std::snprintf(pBuf, size, "%.1f", value);
    if ((written < 0) || (static_cast<size_t>(written) >= size)) {
        ret = ESP_ERR_INVALID_SIZE;
    }

    return ret;
}

esp_err_t MqttLink::sendCommand(const ControlEvent &rEvt) {

    esp_err_t ret = ESP_OK;

    if (xQueueSend(controlQueue_, &rEvt, pdMS_TO_TICKS(QUEUE_SEND_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGW(TAG, "Control queue full, dropped incoming MQTT command");
        ret = ESP_ERR_TIMEOUT;
    }

    return ret;
}

void MqttLink::handleIncomingMessage(const char *pTopic, int topicLen, const char *pData, int dataLen) {

    esp_err_t ret = ESP_OK;
    char topicBuf[MQTT_MAX_TOPIC_LEN];
    char payloadBuf[MQTT_MAX_PAYLOAD_LEN];
    char *segments[MQTT_MAX_SEGMENTS];
    int segmentCount = 0;
    ControlEvent evt = {};

    ret = copyMessage(pTopic, topicLen, pData, dataLen, topicBuf, payloadBuf);
    if (ret == ESP_OK) {
        segmentCount = splitTopic(topicBuf, segments);
        ret = checkCommandTopic(segments, segmentCount);
        if (ret == ESP_OK) {
            ret = parseCommand(segments[MQTT_SEGMENT_INDEX_NAME], payloadBuf, evt);
            if (ret == ESP_OK) {
                ret = sendCommand(evt);
            }
        }
    }

    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "Incoming MQTT message not applied: %s", esp_err_to_name(ret));
    }
}

esp_err_t MqttLink::subscribeCommands() {

    esp_err_t ret = ESP_OK;
    int msgId = 0;

    msgId = esp_mqtt_client_subscribe(client_, MQTT_TOPIC_PERIPHERAL_SET_FILTER, MQTT_QOS);
    if (msgId < 0) {
        ret = ESP_FAIL;
    }

    return ret;
}

void MqttLink::publishAllStates() {

    size_t count = sizeof(kActuators) / sizeof(kActuators[0]);

    for (size_t i = 0; i < count; i++) {
        publishPeripheralState(kActuators[i].pName, pState_->getActuator(kActuators[i].id));
    }

    publishModeState(pState_->getMode());
    publishPeripheralValue(PERIPHERAL_NAME_TEMP_LOW, pState_->getTempLow());
    publishPeripheralValue(PERIPHERAL_NAME_TEMP_HIGH, pState_->getTempHigh());
}

void MqttLink::onConnected() {

    esp_err_t disarmRet = ESP_OK;
    esp_err_t subscribeRet = ESP_OK;

    ESP_LOGI(TAG, "Connected to broker");

    disarmRet = disarmWatchdog();
    if (disarmRet != ESP_OK) {
        ESP_LOGW(TAG, "Could not stop the broker watchdog: %s", esp_err_to_name(disarmRet));
    }

    subscribeRet = subscribeCommands();
    if (subscribeRet != ESP_OK) {
        ESP_LOGE(TAG, "Could not subscribe to the command topics: %s", esp_err_to_name(subscribeRet));
    }

    publishAllStates();
}

void MqttLink::onDisconnected() {

    esp_err_t ret = ESP_OK;

    ESP_LOGW(TAG, "Disconnected from broker");

    ret = armWatchdog();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Could not start the broker watchdog: %s", esp_err_to_name(ret));
    }
}

void MqttLink::eventHandlerTrampoline(void *pHandlerArgs, esp_event_base_t, int32_t eventId, void *pEventData) {

    MqttLink *pLink = nullptr;

    pLink = static_cast<MqttLink *>(pHandlerArgs);
    pLink->handleEvent(eventId, pEventData);
}

void MqttLink::handleEvent(int32_t eventId, void *pEventData) {

    esp_mqtt_event_handle_t pEvent = nullptr;

    pEvent = static_cast<esp_mqtt_event_handle_t>(pEventData);

    switch (static_cast<esp_mqtt_event_id_t>(eventId)) {
        case MQTT_EVENT_CONNECTED:
            onConnected();
            break;
        case MQTT_EVENT_DISCONNECTED:
            onDisconnected();
            break;
        case MQTT_EVENT_DATA:
            handleIncomingMessage(pEvent->topic, pEvent->topic_len, pEvent->data, pEvent->data_len);
            break;
        case MQTT_EVENT_ERROR:
            if (pEvent->error_handle != nullptr) {
                ESP_LOGE(TAG, "MQTT error (type=%d)", pEvent->error_handle->error_type);
            }
            break;
        default:
            break;
    }
}

esp_err_t MqttLink::armWatchdog() {

    esp_err_t ret = ESP_OK;

    if (watchdog_ == nullptr) {
        ret = ESP_ERR_INVALID_STATE;
    } else {
        if (!esp_timer_is_active(watchdog_)) {
            ret = esp_timer_start_once(watchdog_, static_cast<uint64_t>(BROKER_UNREACHABLE_MS) * 1000ULL);
        }
    }

    return ret;
}

esp_err_t MqttLink::disarmWatchdog() {

    esp_err_t ret = ESP_OK;

    if (watchdog_ == nullptr) {
        ret = ESP_ERR_INVALID_STATE;
    } else {
        if (esp_timer_is_active(watchdog_)) {
            ret = esp_timer_stop(watchdog_);
        }
    }

    return ret;
}

void MqttLink::watchdogTrampoline(void *pArg) {

    MqttLink *pLink = nullptr;

    pLink = static_cast<MqttLink *>(pArg);
    pLink->onWatchdogFired();
}

void MqttLink::onWatchdogFired() {

    esp_err_t ret = ESP_OK;

    ESP_LOGW(TAG, "Broker unreachable for %d s", BROKER_UNREACHABLE_MS / 1000);

    if (onUnreachable_ != nullptr) {
        onUnreachable_(pCallbackArg_);
    }

    ret = armWatchdog();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Could not restart the broker watchdog: %s", esp_err_to_name(ret));
    }
}

esp_err_t MqttLink::createWatchdog() {

    esp_err_t ret = ESP_OK;
    esp_timer_create_args_t timerArgs = {};

    timerArgs.callback = &MqttLink::watchdogTrampoline;
    timerArgs.arg = this;
    timerArgs.dispatch_method = ESP_TIMER_TASK;
    timerArgs.name = MQTT_WATCHDOG_NAME;

    ret = esp_timer_create(&timerArgs, &watchdog_);

    return ret;
}

esp_err_t MqttLink::createClient() {

    esp_err_t ret = ESP_OK;
    esp_mqtt_client_config_t cfg = {};

    cfg.broker.address.uri = CONFIG_INCUBATOR_MQTT_BROKER_URI;
    cfg.credentials.client_id = CONFIG_INCUBATOR_MQTT_CLIENT_ID;

    client_ = esp_mqtt_client_init(&cfg);
    if (client_ == nullptr) {
        ret = ESP_FAIL;
    } else {
        ret = esp_mqtt_client_register_event(client_, static_cast<esp_mqtt_event_id_t>(ESP_EVENT_ANY_ID),
                                             &MqttLink::eventHandlerTrampoline, this);
    }

    return ret;
}

esp_err_t MqttLink::start(QueueHandle_t controlQueue, IncubatorState &rState, UnreachableCallback onUnreachable,
                          void *pCallbackArg) {

    esp_err_t ret = ESP_OK;

    if (controlQueue == nullptr) {
        ret = ESP_ERR_INVALID_ARG;
    } else {
        controlQueue_ = controlQueue;
        pState_ = &rState;
        onUnreachable_ = onUnreachable;
        pCallbackArg_ = pCallbackArg;

        ret = createWatchdog();
        if (ret == ESP_OK) {
            ret = createClient();
            if (ret == ESP_OK) {
                ret = armWatchdog();
                if (ret == ESP_OK) {
                    ret = esp_mqtt_client_start(client_);
                }
            }
        }
    }

    return ret;
}

esp_err_t MqttLink::publish(const char *pTopic, const char *pPayload, int retain) {

    esp_err_t ret = ESP_OK;
    int msgId = 0;

    if (client_ == nullptr) {
        ret = ESP_ERR_INVALID_STATE;
    } else {
        msgId = esp_mqtt_client_publish(client_, pTopic, pPayload, MQTT_PUBLISH_LENGTH_AUTO, MQTT_QOS, retain);
        if (msgId < 0) {
            ret = ESP_FAIL;
        }
    }

    return ret;
}

void MqttLink::publishTo(const char *pPrefix, const char *pName, const char *pSuffix, const char *pPayload,
                         int retain) {

    esp_err_t ret = ESP_OK;
    char topic[MQTT_OUT_TOPIC_LEN];

    ret = buildTopic(pPrefix, pName, pSuffix, topic, sizeof(topic));
    if (ret == ESP_OK) {
        ret = publish(topic, pPayload, retain);
    }

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Publishing \"%s%s%s\" failed: %s", pPrefix, pName, pSuffix, esp_err_to_name(ret));
    }
}

void MqttLink::publishValue(const char *pPrefix, const char *pName, const char *pSuffix, float value,
                            int retain) {

    esp_err_t ret = ESP_OK;
    char payload[MQTT_OUT_PAYLOAD_LEN];

    ret = formatValue(value, payload, sizeof(payload));
    if (ret == ESP_OK) {
        publishTo(pPrefix, pName, pSuffix, payload, retain);
    } else {
        ESP_LOGW(TAG, "Could not format the value for \"%s\": %s", pName, esp_err_to_name(ret));
    }
}

void MqttLink::publishSensor(const char *pName, float value) {

    publishValue(MQTT_TOPIC_SENSOR_PREFIX, pName, MQTT_TOPIC_NO_SUFFIX, value, MQTT_RETAIN_OFF);
}

void MqttLink::publishPeripheralValue(const char *pName, float value) {

    publishValue(MQTT_TOPIC_PERIPHERAL_PREFIX, pName, MQTT_TOPIC_PERIPHERAL_STATE_SUFFIX, value, MQTT_RETAIN_ON);
}

void MqttLink::publishPeripheralState(const char *pName, bool on) {

    const char *pPayload = MQTT_PAYLOAD_OFF;

    if (on) {
        pPayload = MQTT_PAYLOAD_ON;
    }

    publishTo(MQTT_TOPIC_PERIPHERAL_PREFIX, pName, MQTT_TOPIC_PERIPHERAL_STATE_SUFFIX, pPayload, MQTT_RETAIN_ON);
}

void MqttLink::publishModeState(IncubatorMode mode) {

    const char *pPayload = MQTT_PAYLOAD_MANUAL;

    if (mode == IncubatorMode::Auto) {
        pPayload = MQTT_PAYLOAD_AUTO;
    }

    publishTo(MQTT_TOPIC_PERIPHERAL_PREFIX, PERIPHERAL_NAME_MODE, MQTT_TOPIC_PERIPHERAL_STATE_SUFFIX, pPayload,
              MQTT_RETAIN_ON);
}
