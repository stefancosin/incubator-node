#include "wifi_connect.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_netif.h"
#include <cstring>

static const char *TAG = "wifi_connect";

#define WIFI_CONNECTED_BIT BIT0

/* Failed attempts on one network before trying the other. A failed attempt
   takes ~2.4 s (a scan, then the disconnect event), so this is a few
   seconds of patience per network - enough to ride out a momentary dropout
   without clinging to a network that isn't there. */
#define WIFI_ATTEMPTS_PER_NETWORK 3

struct WifiNetwork {
    const char *pSsid;
    const char *pPassword;
};

/* The second entry is optional: an empty SSID means "not configured" */
static const WifiNetwork kNetworks[] = {
    {CONFIG_INCUBATOR_WIFI_SSID,   CONFIG_INCUBATOR_WIFI_PASSWORD},
    {CONFIG_INCUBATOR_WIFI_SSID_2, CONFIG_INCUBATOR_WIFI_PASSWORD_2},
};

void WifiConnection::eventHandlerTrampoline(void *pArg, esp_event_base_t base, int32_t id, void *pData) {
    static_cast<WifiConnection *>(pArg)->handleEvent(base, id, pData);
}

void WifiConnection::advanceNetwork() {
    networkIndex_ = (networkIndex_ + 1) % networkCount_;
    failedAttempts_ = 0;
}

void WifiConnection::connectTo(int index) {

    wifi_config_t cfg = {};
    std::strncpy((char *) cfg.sta.ssid, kNetworks[index].pSsid, sizeof(cfg.sta.ssid) - 1);
    std::strncpy((char *) cfg.sta.password, kNetworks[index].pPassword, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_LOGI(TAG, "Connecting to WiFi SSID \"%s\"", kNetworks[index].pSsid);

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (err == ESP_OK) {
        err = esp_wifi_connect();
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not start connecting: %s", esp_err_to_name(err));
    }
}

void WifiConnection::handleEvent(esp_event_base_t base, int32_t id, void *pData) {

    if ((base == WIFI_EVENT) && (id == WIFI_EVENT_STA_START)) {
        connectTo(networkIndex_);
    } else if ((base == WIFI_EVENT) && (id == WIFI_EVENT_STA_DISCONNECTED)) {
        auto *pInfo = static_cast<wifi_event_sta_disconnected_t *>(pData);
        ESP_LOGW(TAG, "Disconnected from \"%s\", reason=%d", kNetworks[networkIndex_].pSsid, pInfo->reason);

        if (switchRequested_.exchange(false)) {
            advanceNetwork();
        } else {
            failedAttempts_++;
            if ((networkCount_ > 1) && (failedAttempts_ >= WIFI_ATTEMPTS_PER_NETWORK)) {
                advanceNetwork();
            }
        }

        connectTo(networkIndex_);
    } else if ((base == IP_EVENT) && (id == IP_EVENT_STA_GOT_IP)) {
        failedAttempts_ = 0;
        xEventGroupSetBits(eventGroup_, WIFI_CONNECTED_BIT);
    }
}

void WifiConnection::switchToNextNetwork() {

    if (networkCount_ < 2) {
        return;
    }

    switchRequested_ = true;
    esp_wifi_disconnect(); /* -> STA_DISCONNECTED -> handleEvent() connects to the next one */
}

esp_err_t WifiConnection::connectAndWait() {

    eventGroup_ = xEventGroupCreate();
    if (eventGroup_ == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    networkCount_ = (kNetworks[1].pSsid[0] != '\0') ? 2 : 1;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t initCfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&initCfg));

    esp_event_handler_instance_t instanceWifi;
    esp_event_handler_instance_t instanceIp;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                          &WifiConnection::eventHandlerTrampoline,
                                                          this, &instanceWifi));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                          &WifiConnection::eventHandlerTrampoline,
                                                          this, &instanceIp));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start()); /* -> STA_START -> handleEvent() starts the first attempt */

    /* No timeout on purpose: with nothing to talk to there is nothing useful
       to do instead, and handleEvent() keeps alternating networks meanwhile */
    xEventGroupWaitBits(eventGroup_, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);

    ESP_LOGI(TAG, "WiFi connected to \"%s\"", kNetworks[networkIndex_].pSsid);
    return ESP_OK;
}
