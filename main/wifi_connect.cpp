#include "wifi_connect.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_netif.h"
#include <cstring>

static const char *TAG = "wifi_connect";

struct WifiNetwork {
    const char *pSsid;
    const char *pPassword;
};

static const WifiNetwork kNetworks[WIFI_MAX_NETWORKS] = {
    {CONFIG_INCUBATOR_WIFI_SSID,   CONFIG_INCUBATOR_WIFI_PASSWORD},
    {CONFIG_INCUBATOR_WIFI_SSID_2, CONFIG_INCUBATOR_WIFI_PASSWORD_2},
};

static bool networkConfigured(const WifiNetwork *pNetwork) {

    bool configured = false;

    if ((pNetwork->pSsid[0] != '\0') && (pNetwork->pPassword[0] != '\0')) {
        configured = true;
    }

    return configured;
}

void WifiConnection::eventHandlerTrampoline(void *pArg, esp_event_base_t base, int32_t id, void *pData) {

    WifiConnection *pWifi = nullptr;

    pWifi = static_cast<WifiConnection *>(pArg);
    pWifi->handleEvent(base, id, pData);
}

void WifiConnection::advanceNetwork() {

    networkIndex_ = (networkIndex_ + 1) % WIFI_MAX_NETWORKS;
    failedAttempts_ = 0;
}

esp_err_t WifiConnection::connectTo(int index) {

    esp_err_t ret = ESP_OK;
    wifi_config_t cfg = {};

    std::strncpy(reinterpret_cast<char *>(cfg.sta.ssid), kNetworks[index].pSsid, sizeof(cfg.sta.ssid) - 1);
    std::strncpy(reinterpret_cast<char *>(cfg.sta.password), kNetworks[index].pPassword, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_LOGI(TAG, "Connecting to WiFi SSID \"%s\"", kNetworks[index].pSsid);

    ret = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (ret == ESP_OK) {
        ret = esp_wifi_connect();
    }

    return ret;
}

esp_err_t WifiConnection::handleDisconnected(void *pData) {

    esp_err_t ret = ESP_OK;
    const wifi_event_sta_disconnected_t *pInfo = nullptr;

    pInfo = static_cast<const wifi_event_sta_disconnected_t *>(pData);
    ESP_LOGW(TAG, "Disconnected from \"%s\", reason=%d", kNetworks[networkIndex_].pSsid, pInfo->reason);

    if (switchRequested_.exchange(false)) {
        advanceNetwork();
    } else {
        failedAttempts_++;
        if (failedAttempts_ >= WIFI_ATTEMPTS_PER_NETWORK) {
            advanceNetwork();
        }
    }

    ret = connectTo(networkIndex_);

    return ret;
}

void WifiConnection::handleEvent(esp_event_base_t base, int32_t id, void *pData) {

    esp_err_t ret = ESP_OK;

    if (base == WIFI_EVENT) {
        switch (id) {
            case WIFI_EVENT_STA_START:
                ret = connectTo(networkIndex_);
                break;
            case WIFI_EVENT_STA_DISCONNECTED:
                ret = handleDisconnected(pData);
                break;
            default:
                break;
        }
    }

    if ((base == IP_EVENT) && (id == IP_EVENT_STA_GOT_IP)) {
        failedAttempts_ = 0;
        xEventGroupSetBits(eventGroup_, WIFI_CONNECTED_BIT);
    }

    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Could not start connecting: %s", esp_err_to_name(ret));
    }
}

esp_err_t WifiConnection::switchToNextNetwork() {

    esp_err_t ret = ESP_OK;

    switchRequested_ = true;
    ret = esp_wifi_disconnect();
    if (ret != ESP_OK) {
        switchRequested_ = false;
    }

    return ret;
}

esp_err_t WifiConnection::initNetworkStack() {

    esp_err_t ret = ESP_OK;
    esp_netif_t *pNetif = nullptr;

    ret = esp_netif_init();
    if (ret == ESP_OK) {
        ret = esp_event_loop_create_default();
        if (ret == ESP_OK) {
            pNetif = esp_netif_create_default_wifi_sta();
            if (pNetif == nullptr) {
                ret = ESP_FAIL;
            }
        }
    }

    return ret;
}

esp_err_t WifiConnection::initWifiDriver() {

    esp_err_t ret = ESP_OK;
    wifi_init_config_t initCfg = WIFI_INIT_CONFIG_DEFAULT();

    ret = esp_wifi_init(&initCfg);
    if (ret == ESP_OK) {
        ret = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                  &WifiConnection::eventHandlerTrampoline, this, nullptr);
        if (ret == ESP_OK) {
            ret = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                      &WifiConnection::eventHandlerTrampoline, this, nullptr);
        }
    }

    return ret;
}

esp_err_t WifiConnection::startWifi() {

    esp_err_t ret = ESP_OK;

    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret == ESP_OK) {
        ret = esp_wifi_start();
    }

    return ret;
}

esp_err_t WifiConnection::bringUp() {

    esp_err_t ret = ESP_OK;

    ret = initNetworkStack();
    if (ret == ESP_OK) {
        ret = initWifiDriver();
        if (ret == ESP_OK) {
            ret = startWifi();
        }
    }

    return ret;
}

esp_err_t WifiConnection::checkConfig() {

    esp_err_t ret = ESP_OK;

    for (int i = 0; (i < WIFI_MAX_NETWORKS) && (ret == ESP_OK); i++) {
        if (!networkConfigured(&kNetworks[i])) {
            ESP_LOGE(TAG, "WiFi network %d is not configured, set its SSID and password with idf.py menuconfig", i + 1);
            ret = ESP_ERR_INVALID_STATE;
        }
    }

    return ret;
}

void WifiConnection::waitForIp() {

    xEventGroupWaitBits(eventGroup_, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
    ESP_LOGI(TAG, "WiFi connected to \"%s\"", kNetworks[networkIndex_].pSsid);
}

esp_err_t WifiConnection::connectAndWait() {

    esp_err_t ret = ESP_OK;

    ret = checkConfig();
    if (ret == ESP_OK) {
        eventGroup_ = xEventGroupCreate();
        if (eventGroup_ == nullptr) {
            ret = ESP_ERR_NO_MEM;
        } else {
            ret = bringUp();
            if (ret == ESP_OK) {
                waitForIp();
            }
        }
    }

    return ret;
}
