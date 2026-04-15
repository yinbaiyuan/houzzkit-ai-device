#include "houzzkit_ble_provisioning_coordinator.h"

#include <esp_log.h>
#include <esp_event.h>
#include <esp_wifi.h>

#include "application.h"
#include "assets/lang_config.h"
#include "houzzkit_ble_identity.h"
#include "miniapp_server_profile_store.h"
#include "wifi_manager.h"
#include "ssid_manager.h"

namespace {

constexpr char kTag[] = "HouzzkitBleCoord";
constexpr EventBits_t kServerProfileReadyBit = 1 << 0;
constexpr EventBits_t kWifiConnectedBit = 1 << 1;
constexpr EventBits_t kWifiFailedBit = 1 << 2;
constexpr char kWifiConnectingMessage[] = "Connecting WiFi...";

bool EnsureWifiStaStarted() {
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_err_t err = esp_wifi_get_mode(&mode);
    if (err != ESP_OK || (mode != WIFI_MODE_STA && mode != WIFI_MODE_APSTA)) {
        err = esp_wifi_set_mode(WIFI_MODE_STA);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "Failed to switch WiFi to STA mode: %s", esp_err_to_name(err));
            return false;
        }
    }

    err = esp_wifi_start();
    if (err != ESP_OK && err != ESP_ERR_WIFI_CONN && err != ESP_ERR_WIFI_NOT_STOPPED) {
        ESP_LOGW(kTag, "Failed to start WiFi before BLE provisioning connect: %s",
                 esp_err_to_name(err));
        return false;
    }
    return true;
}

void ProvisioningWifiEventHandler(void* arg, esp_event_base_t event_base, int32_t event_id,
                                  void* event_data) {
    auto event_group = static_cast<EventGroupHandle_t>(arg);
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupSetBits(event_group, kWifiFailedBit);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        xEventGroupSetBits(event_group, kWifiConnectedBit);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(event_group, kWifiConnectedBit);
    }
    (void)event_data;
}

}  // namespace

HouzzkitBleProvisioningCoordinator::HouzzkitBleProvisioningCoordinator() {
    event_group_ = xEventGroupCreate();

    HouzzkitBleProvisioningCallbacks callbacks;
    callbacks.on_connect_wifi = [this](const std::string& ssid, const std::string& password) {
        return ConnectToWifi(ssid, password);
    };
    callbacks.on_save_server_profile = [this](const MiniappServerProfile& profile) {
        return SaveServerProfile(profile);
    };
    ble_service_.SetCallbacks(callbacks);
}

HouzzkitBleProvisioningCoordinator::~HouzzkitBleProvisioningCoordinator() {
    ble_service_.Stop();
    if (event_group_ != nullptr) {
        vEventGroupDelete(event_group_);
    }
}

void HouzzkitBleProvisioningCoordinator::SetProfileReadyCallback(
    std::function<void()> callback) {
    on_profile_ready_ = std::move(callback);
}

void HouzzkitBleProvisioningCoordinator::HandleNetworkEvent(NetworkEvent event,
                                                            const std::string& data) {
    (void)data;
    std::lock_guard<std::mutex> lock(mutex_);
    switch (event) {
        case NetworkEvent::WifiConfigModeEnter:
            session_active_ = true;
            profile_ready_ = false;
            xEventGroupClearBits(event_group_, kServerProfileReadyBit);
            ble_service_.BeginProvisioningSession(false);
            EnsureBleServiceRunningLocked();
            break;
        case NetworkEvent::WifiConfigModeExit:
        case NetworkEvent::Connected:
            EnsureBleServiceRunningLocked();
            break;
        case NetworkEvent::Disconnected:
        case NetworkEvent::Scanning:
        case NetworkEvent::Connecting:
        case NetworkEvent::ModemDetecting:
        case NetworkEvent::ModemErrorNoSim:
        case NetworkEvent::ModemErrorRegDenied:
        case NetworkEvent::ModemErrorInitFailed:
        case NetworkEvent::ModemErrorTimeout:
            break;
    }
}

bool HouzzkitBleProvisioningCoordinator::WaitForServerProfile(int timeout_ms) const {
    if (!HasPendingProvisioningSession()) {
        return false;
    }
    EventBits_t bits = xEventGroupWaitBits(event_group_, kServerProfileReadyBit, pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    return (bits & kServerProfileReadyBit) != 0;
}

bool HouzzkitBleProvisioningCoordinator::HasPendingProvisioningSession() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return session_active_ && !profile_ready_;
}

bool HouzzkitBleProvisioningCoordinator::ConnectToWifi(const std::string& ssid,
                                                       const std::string& password) {
    auto& app = Application::GetInstance();
    app.Alert(Lang::Strings::WIFI_CONFIG_MODE, kWifiConnectingMessage, "gear",
              Lang::Sounds::OGG_POPUP);

    if (!EnsureWifiStaStarted()) {
        return false;
    }

    EventGroupHandle_t event_group = xEventGroupCreate();
    esp_event_handler_instance_t wifi_event_instance;
    esp_event_handler_instance_t ip_event_instance;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &ProvisioningWifiEventHandler,
                                                        event_group, &wifi_event_instance));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &ProvisioningWifiEventHandler,
                                                        event_group, &ip_event_instance));

    esp_err_t scan_stop_err = esp_wifi_scan_stop();
    if (scan_stop_err != ESP_OK && scan_stop_err != ESP_ERR_WIFI_STATE) {
        ESP_LOGW(kTag, "Failed to stop WiFi scan before connect: %s",
                 esp_err_to_name(scan_stop_err));
    }
    xEventGroupClearBits(event_group, kWifiConnectedBit | kWifiFailedBit);

    wifi_config_t wifi_config = {};
    strlcpy(reinterpret_cast<char*>(wifi_config.sta.ssid), ssid.c_str(),
            sizeof(wifi_config.sta.ssid));
    strlcpy(reinterpret_cast<char*>(wifi_config.sta.password), password.c_str(),
            sizeof(wifi_config.sta.password));
    wifi_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wifi_config.sta.failure_retry_cnt = 1;

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    esp_err_t connect_result = esp_wifi_connect();
    if (connect_result != ESP_OK) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event_instance);
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_instance);
        vEventGroupDelete(event_group);
        return false;
    }

    EventBits_t bits = xEventGroupWaitBits(event_group, kWifiConnectedBit | kWifiFailedBit,
                                           pdTRUE, pdFALSE, pdMS_TO_TICKS(10000));

    esp_wifi_disconnect();
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event_instance);
    esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_instance);
    vEventGroupDelete(event_group);

    if ((bits & kWifiConnectedBit) == 0) {
        return false;
    }

    SsidManager::GetInstance().AddSsid(ssid, password);
    WifiManager::GetInstance().StartStation();
    return true;
}

bool HouzzkitBleProvisioningCoordinator::SaveServerProfile(const MiniappServerProfile& profile) {
    MiniappServerProfileStore store;
    if (!store.Save(profile)) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        profile_ready_ = true;
        session_active_ = false;
        xEventGroupSetBits(event_group_, kServerProfileReadyBit);
        EnsureBleServiceRunningLocked();
    }

    ESP_LOGI(kTag, "Miniapp MQTT profile saved");
    if (on_profile_ready_ != nullptr) {
        on_profile_ready_();
    }
    return true;
}

void HouzzkitBleProvisioningCoordinator::EnsureBleServiceRunningLocked() {
    if (ble_service_.IsRunning()) {
        return;
    }
    ble_service_.Start(HouzzkitBleIdentity::GetProvisioningDeviceName(), true);
}
