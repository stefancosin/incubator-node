#include "sensor_task.h"
#include "incubator_config.h"
#include "incubator_events.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "sensor_task";

void SensorTask::taskEntry(void *pvParameters) {

    SensorTask *pTask = nullptr;

    pTask = static_cast<SensorTask *>(pvParameters);
    pTask->run();
}

void SensorTask::run() {

    esp_err_t ret = ESP_OK;
    float humidity = 0.0f;
    float temperature = 0.0f;
    bool valid = false;
    ControlEvent evt{};

    ret = dht11_.init(DHT11_GPIO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "DHT11 init failed: %s", esp_err_to_name(ret));
    }

    for (;;) {

        humidity = 0.0f;
        temperature = 0.0f;
        valid = false;

        ret = dht11_.read(humidity, temperature);
        if (ret == ESP_OK) {
            valid = true;
            pMqtt_->publishSensor(SENSOR_NAME_TEMPERATURE, temperature);
            pMqtt_->publishSensor(SENSOR_NAME_HUMIDITY, humidity);
        } else {
            ESP_LOGW(TAG, "DHT11 read failed: %s", esp_err_to_name(ret));
        }

        evt.type = ControlEventType::SensorReading;
        evt.data.sensor.temperature = temperature;
        evt.data.sensor.humidity = humidity;
        evt.data.sensor.valid = valid;

        if (xQueueSend(controlQueue_, &evt, pdMS_TO_TICKS(QUEUE_SEND_TIMEOUT_MS)) != pdTRUE) {
            ESP_LOGW(TAG, "control queue full, dropped sensor reading");
        }

        vTaskDelay(pdMS_TO_TICKS(SENSOR_READ_INTERVAL_MS));
    }
}

esp_err_t SensorTask::start(QueueHandle_t controlQueue, MqttLink& rMqtt) {

    esp_err_t ret = ESP_OK;
    BaseType_t created = pdFAIL;

    controlQueue_ = controlQueue;
    pMqtt_ = &rMqtt;

    created = xTaskCreatePinnedToCore(&SensorTask::taskEntry, "sensor_task", SENSOR_TASK_STACK_BYTES,
                                      this, TASK_PRIORITY, nullptr, SENSOR_TASK_CORE);
    if (created != pdPASS) {
        ret = ESP_ERR_NO_MEM;
    }

    return ret;
}
