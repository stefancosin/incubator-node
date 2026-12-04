#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "dht11.h"
#include "mqtt_link.h"

class SensorTask {
public:
    esp_err_t start(QueueHandle_t controlQueue, MqttLink& rMqtt);

private:
    QueueHandle_t controlQueue_ = nullptr;
    MqttLink *pMqtt_ = nullptr;
    Dht11 dht11_;

    static void taskEntry(void *pvParameters);
    void run();
};

#endif /* SENSOR_TASK_H */
