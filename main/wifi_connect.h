#ifndef WIFI_CONNECT_H
#define WIFI_CONNECT_H

#include <atomic>
#include "esp_err.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

class WifiConnection {
public:
    /// Brings up WiFi station mode and blocks until an IP is obtained on one
    /// of the configured networks (the primary SSID, plus the optional
    /// fallback). It never gives up: after a few failed attempts on one
    /// network it moves on to the other and keeps alternating, and the same
    /// logic stays active after the first connection, so a network that
    /// disappears is followed automatically instead of leaving the node
    /// offline until the next reboot.
    esp_err_t connectAndWait();

    /// Leaves the current network for the other configured one (no-op when
    /// only one is configured). Meant for a higher layer that knows the
    /// network is useless even though WiFi itself is still up - e.g. the
    /// MQTT broker can't be reached on it. Safe to call from any task.
    void switchToNextNetwork();

private:
    EventGroupHandle_t eventGroup_ = nullptr;
    int networkCount_ = 1;
    int networkIndex_ = 0;
    int failedAttempts_ = 0;
    std::atomic<bool> switchRequested_{false};

    static void eventHandlerTrampoline(void *pArg, esp_event_base_t base, int32_t id, void *pData);
    void handleEvent(esp_event_base_t base, int32_t id, void *pData);
    void connectTo(int index);
    void advanceNetwork();
};

#endif /* WIFI_CONNECT_H */
