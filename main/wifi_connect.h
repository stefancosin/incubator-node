#ifndef WIFI_CONNECT_H
#define WIFI_CONNECT_H

#include <atomic>
#include "esp_bit_defs.h"
#include "esp_err.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define WIFI_CONNECTED_BIT          BIT0
#define WIFI_MAX_NETWORKS           2
#define WIFI_ATTEMPTS_PER_NETWORK   3

class WifiConnection {
public:
    esp_err_t connectAndWait();
    esp_err_t switchToNextNetwork();

private:
    EventGroupHandle_t eventGroup_ = nullptr;
    int networkIndex_ = 0;
    int failedAttempts_ = 0;
    std::atomic<bool> switchRequested_{false};

    static void eventHandlerTrampoline(void *pArg, esp_event_base_t base, int32_t id, void *pData);
    void handleEvent(esp_event_base_t base, int32_t id, void *pData);
    esp_err_t handleDisconnected(void *pData);
    esp_err_t connectTo(int index);
    void advanceNetwork();
    esp_err_t initNetworkStack();
    esp_err_t initWifiDriver();
    esp_err_t startWifi();
    esp_err_t bringUp();
    esp_err_t checkConfig();
    void waitForIp();
};

#endif /* WIFI_CONNECT_H */
