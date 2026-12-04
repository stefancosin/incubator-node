#include "incubator_state.h"
#include "incubator_events.h"
#include "wifi_connect.h"
#include "mqtt_link.h"
#include "sensor_task.h"
#include "control_task.h"
#include "motor_task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static const char *TAG = "main";

// Called by MqttLink when the broker stays unreachable, makes WiFi try its other network //
static void switchWifiNetwork(void *pArg) {

    esp_err_t ret = ESP_OK;
    WifiConnection *pWifi = nullptr;

    pWifi = static_cast<WifiConnection *>(pArg);
    ret = pWifi->switchToNextNetwork();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Switching the WiFi network failed: %s", esp_err_to_name(ret));
    }
}

extern "C" void app_main(void) {

    static IncubatorState state;
    static WifiConnection wifi;
    static MqttLink mqtt;
    static ControlTask controlTask;
    static MotorTask motorTask;
    static SensorTask sensorTask;
    esp_err_t ret = ESP_OK;
    QueueHandle_t controlQueue = nullptr;
    QueueHandle_t motorQueue = nullptr;

    // Shared state, protected by its own mutex //
    ret = state.init();
    ESP_ERROR_CHECK(ret);

    // The WiFi driver needs NVS, erase and retry if it is full or written by a newer version //
    ret = nvs_flash_init();
    if ((ret == ESP_ERR_NVS_NO_FREE_PAGES) || (ret == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        ret = nvs_flash_erase();
        ESP_ERROR_CHECK(ret);
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Blocks until a network is joined, the node is controlled by the platform //
    ret = wifi.connectAndWait();
    ESP_ERROR_CHECK(ret);

    // controlQueue: SensorTask and MqttLink -> ControlTask //
    controlQueue = xQueueCreate(CONTROL_QUEUE_LENGTH, sizeof(ControlEvent));
    // motorQueue: ControlTask -> MotorTask //
    motorQueue = xQueueCreate(MOTOR_QUEUE_LENGTH, sizeof(MotorCmd));
    if ((controlQueue == nullptr) || (motorQueue == nullptr)) {
        ESP_LOGE(TAG, "Failed to create the task queues");
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    }

    ret = mqtt.start(controlQueue, state, &switchWifiNetwork, &wifi);
    ESP_ERROR_CHECK(ret);

    ret = controlTask.start(controlQueue, motorQueue, state, mqtt);
    ESP_ERROR_CHECK(ret);
    ret = motorTask.start(motorQueue, state, mqtt);
    ESP_ERROR_CHECK(ret);
    ret = sensorTask.start(controlQueue, mqtt);
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "Incubator node started");
}
