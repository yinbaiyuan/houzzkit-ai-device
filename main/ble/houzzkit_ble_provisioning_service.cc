#include "houzzkit_ble_provisioning_service.h"

#include <algorithm>
#include <memory>

#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_wifi.h>

#include <cJSON.h>

#include "audio_codec.h"
#include "application.h"
#include "board.h"
#include "houzzkit_ble_device_settings.h"
#include "houzzkit_ble_identity.h"
#include "settings.h"
#include "system_info.h"

namespace {

constexpr char kTag[] = "HouzzkitBle";
constexpr char kBleConfigServiceUuid[] = "2F8A7C3C-9B6E-3A5F-8D2C-7E1B4F6A9C3D";
constexpr char kBleServiceUuid[] = "2F8A7C4C-9B6E-3A5F-8D2C-7E1B4F6A9C3D";
constexpr char kBleCharacteristicRxUuid[] = "2F8A7C4D-9B6E-3A5F-8D2C-7E1B4F6A9C3D";
constexpr char kBleCharacteristicTxUuid[] = "2F8A7C4E-9B6E-3A5F-8D2C-7E1B4F6A9C3D";
constexpr uint8_t kBleProtoVersionMajor = 0x00;
constexpr uint8_t kBleProtoVersionMinor = 0x01;
constexpr uint8_t kBleProtoVersionPatch = 0x00;
constexpr uint8_t kPushAccessPointsDataCmd = 3;
constexpr uint32_t kMiniappReconnectRestartDelayMs = 500;
constexpr uint32_t kMiniappReconnectAdvertisingDelayMs = 1200;
constexpr char kHaSettingsNamespace[] = "miniapp_ha";
constexpr char kHaEncryptionKey[] = "enc_key";
constexpr char kHaNoisePskKey[] = "noise_psk";
constexpr char kHaUrlKey[] = "ha_url";
constexpr char kHaApiKey[] = "ha_api";
constexpr char kHaTokenKey[] = "ha_token";
constexpr char kHaMcpUrlKey[] = "mcp_url";
constexpr char kHaDeviceIdKey[] = "device_id";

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
        ESP_LOGW(kTag, "Failed to start WiFi for miniapp provisioning: %s",
                 esp_err_to_name(err));
        return false;
    }
    return true;
}

void StartWifiScanIfPossible() {
    if (!EnsureWifiStaStarted()) {
        return;
    }

    esp_err_t err = esp_wifi_scan_start(nullptr, false);
    if (err != ESP_OK && err != ESP_ERR_WIFI_STATE) {
        ESP_LOGW(kTag, "Failed to start WiFi scan: %s", esp_err_to_name(err));
    }
}

std::string GetJsonString(const cJSON* root, const char* key) {
    const cJSON* item = cJSON_GetObjectItem(root, key);
    return cJSON_IsString(item) ? item->valuestring : "";
}

int GetJsonInt(const cJSON* root, const char* key, int default_value) {
    const cJSON* item = cJSON_GetObjectItem(root, key);
    return cJSON_IsNumber(item) ? item->valueint : default_value;
}

std::vector<wifi_ap_record_t> GetCurrentAccessPoints() {
    uint16_t ap_num = 0;
    esp_err_t err = esp_wifi_scan_get_ap_num(&ap_num);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "WiFi scan results unavailable yet: %s", esp_err_to_name(err));
        return {};
    }

    std::vector<wifi_ap_record_t> access_points(ap_num);
    if (ap_num > 0) {
        err = esp_wifi_scan_get_ap_records(&ap_num, access_points.data());
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "Failed to read WiFi scan results: %s", esp_err_to_name(err));
            return {};
        }
        access_points.resize(ap_num);
    }
    return access_points;
}

}  // namespace

HouzzkitBleProvisioningService::HouzzkitBleProvisioningService() {
    proto_parse_.SetCallbacks(this);
    RegisterProto();
}

HouzzkitBleProvisioningService::~HouzzkitBleProvisioningService() {
    Stop();
}

void HouzzkitBleProvisioningService::SetCallbacks(
    const HouzzkitBleProvisioningCallbacks& callbacks) {
    callbacks_ = callbacks;
}

void HouzzkitBleProvisioningService::BeginProvisioningSession(bool erase_token) {
    proto_parse_.SetConfiguringWifi(erase_token);
}

bool HouzzkitBleProvisioningService::Start(const std::string& device_name,
                                           bool enable_config_service) {
    ESP_LOGI(kTag, "Starting miniapp BLE provisioning as %s", device_name.c_str());
    device_name_ = device_name;
    enable_config_service_ = enable_config_service;
    restart_scheduled_ = false;

    if (ble_server_ == nullptr) {
        if (!NimBLEDevice::init(device_name)) {
            ESP_LOGE(kTag, "Failed to initialize NimBLE");
            return false;
        }
        NimBLEDevice::setDeviceName(device_name);

        ble_server_ = NimBLEDevice::createServer();
        if (ble_server_ == nullptr) {
            ESP_LOGE(kTag, "Failed to create BLE server");
            return false;
        }
        ble_server_->setCallbacks(this);

        ble_service_ = ble_server_->createService(kBleServiceUuid);
        if (ble_service_ == nullptr) {
            ESP_LOGE(kTag, "Failed to create BLE service");
            return false;
        }

        ble_tx_characteristic_ =
            ble_service_->createCharacteristic(kBleCharacteristicTxUuid, NIMBLE_PROPERTY::NOTIFY);
        ble_rx_characteristic_ =
            ble_service_->createCharacteristic(kBleCharacteristicRxUuid, NIMBLE_PROPERTY::WRITE);
        if (ble_tx_characteristic_ == nullptr || ble_rx_characteristic_ == nullptr) {
            ESP_LOGE(kTag, "Failed to create BLE characteristics");
            return false;
        }
        ble_rx_characteristic_->setCallbacks(this);

        BLEAdvertisementData advertising_data;
        uint8_t version_data[] = {0x09, 0xFF, 'h', 'z', 'k', 't', 'd', kBleProtoVersionMajor,
                                  kBleProtoVersionMinor, kBleProtoVersionPatch};
        advertising_data.addData(version_data, sizeof(version_data));

        BLEAdvertisementData scan_response_data;
        scan_response_data.setName(device_name);

        NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
        if (advertising == nullptr) {
            ESP_LOGE(kTag, "Failed to get BLE advertising instance");
            return false;
        }
        advertising->setAdvertisementData(advertising_data);
        advertising->enableScanResponse(true);
        advertising->setScanResponseData(scan_response_data);
    }

    NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
    if (advertising == nullptr) {
        ESP_LOGE(kTag, "Failed to get BLE advertising instance");
        return false;
    }
    if (enable_config_service) {
        advertising->addServiceUUID(kBleConfigServiceUuid);
    } else {
        advertising->removeServiceUUID(kBleConfigServiceUuid);
    }

    if (!advertising->start()) {
        ESP_LOGE(kTag, "Failed to start BLE advertising");
        return false;
    }

    ESP_LOGI(kTag, "Miniapp BLE advertising started");
    running_ = true;
    return true;
}

void HouzzkitBleProvisioningService::Stop() {
    StopPushAccessPoints();
    if (!running_) {
        return;
    }

    ESP_LOGI(kTag, "Stopping miniapp BLE provisioning");
    if (ble_server_ != nullptr && ble_server_->getAdvertising() != nullptr) {
        ble_server_->getAdvertising()->stop();
    }
    NimBLEDevice::deinit(true);
    ble_server_ = nullptr;
    ble_service_ = nullptr;
    ble_tx_characteristic_ = nullptr;
    ble_rx_characteristic_ = nullptr;
    connected_conn_handle_ = BLE_HS_CONN_HANDLE_NONE;
    running_ = false;
}

void HouzzkitBleProvisioningService::onConnect(NimBLEServer* server, NimBLEConnInfo& conn_info) {
    ESP_LOGI(kTag, "Miniapp BLE client connected: %s",
             conn_info.getAddress().toString().c_str());
    connected_conn_handle_ = conn_info.getConnHandle();
    server->updateConnParams(conn_info.getConnHandle(), 24, 48, 0, 180);
    NimBLEDevice::startAdvertising();
}

void HouzzkitBleProvisioningService::onDisconnect(NimBLEServer* server, NimBLEConnInfo& conn_info,
                                                  int reason) {
    ESP_LOGI(kTag, "Miniapp BLE client disconnected, reason=%d", reason);
    if (connected_conn_handle_ == conn_info.getConnHandle()) {
        connected_conn_handle_ = BLE_HS_CONN_HANDLE_NONE;
    }
    StopPushAccessPoints();
    NimBLEDevice::startAdvertising();
}

void HouzzkitBleProvisioningService::onMTUChange(uint16_t mtu, NimBLEConnInfo& conn_info) {
    ESP_LOGI(kTag, "Miniapp BLE MTU updated: %u for connection=%u", mtu,
             conn_info.getConnHandle());
}

void HouzzkitBleProvisioningService::onWrite(NimBLECharacteristic* characteristic,
                                             NimBLEConnInfo& conn_info) {
    (void)conn_info;
    ReceiveData(characteristic->getValue());
}

void HouzzkitBleProvisioningService::OnProtoParseComplete(uint8_t cmd, const uint8_t* payload,
                                                          uint16_t length) {
    std::lock_guard<std::mutex> lock(proto_mutex_);
    auto it = proto_callback_map_.find(cmd);
    if (it == proto_callback_map_.end()) {
        ESP_LOGW(kTag, "Unsupported BLE command: %u", cmd);
        proto_parse_.ProtoBegin(cmd).pushUint8(1).ProtoSend();
        return;
    }

    proto_parse_.deBegin(payload, length);
    if (!it->second()) {
        ESP_LOGE(kTag, "BLE command %u failed", cmd);
    }
}

void HouzzkitBleProvisioningService::OnProtoParseSend(uint8_t cmd, const uint8_t* payload,
                                                      uint16_t length) {
    (void)cmd;
    SendData(payload, length);
}

void HouzzkitBleProvisioningService::SendData(const uint8_t* data, size_t length) {
    if (ble_tx_characteristic_ == nullptr) {
        return;
    }
    ble_tx_characteristic_->notify(data, length);
    vTaskDelay(pdMS_TO_TICKS(20));
}

void HouzzkitBleProvisioningService::ReceiveData(const std::string& data) {
    std::lock_guard<std::mutex> lock(proto_mutex_);
    proto_parse_.Parse(reinterpret_cast<const uint8_t*>(data.data()),
                       static_cast<uint32_t>(data.length()));
}

void HouzzkitBleProvisioningService::ScheduleRestartForMiniappReconnect() {
    if (restart_scheduled_) {
        return;
    }
    restart_scheduled_ = true;

    xTaskCreate(
        [](void* arg) {
            auto* self = static_cast<HouzzkitBleProvisioningService*>(arg);
            vTaskDelay(pdMS_TO_TICKS(kMiniappReconnectRestartDelayMs));

            ESP_LOGI(kTag, "Simulating legacy BLE reconnect flow for miniapp");
            self->Stop();
            vTaskDelay(pdMS_TO_TICKS(kMiniappReconnectAdvertisingDelayMs));
            self->Start(self->device_name_, self->enable_config_service_);

            vTaskDelete(nullptr);
        },
        "hk_ble_restart", 4096, this, 5, nullptr);
}

void HouzzkitBleProvisioningService::PushAccessPoints() {
    if (push_ap_timer_ != nullptr) {
        return;
    }

    StartWifiScanIfPossible();

    esp_timer_create_args_t timer_args = {
        .callback =
            [](void* arg) {
                auto* self = static_cast<HouzzkitBleProvisioningService*>(arg);
                StartWifiScanIfPossible();
                auto access_points = GetCurrentAccessPoints();
                std::lock_guard<std::mutex> lock(self->proto_mutex_);
                self->proto_parse_.ProtoBegin(kPushAccessPointsDataCmd)
                    .pushUint8(static_cast<uint8_t>(access_points.size()));
                for (const auto& access_point : access_points) {
                    self->proto_parse_.pushString8(
                        std::string(reinterpret_cast<const char*>(access_point.ssid)))
                        .pushInt8(access_point.rssi)
                        .pushUint8(access_point.authmode);
                }
                self->proto_parse_.ProtoSend();
            },
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "hk_push_ap_timer",
        .skip_unhandled_events = true,
    };
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &push_ap_timer_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(push_ap_timer_, 5 * 1000000ULL));
}

void HouzzkitBleProvisioningService::StopPushAccessPoints() {
    if (push_ap_timer_ == nullptr) {
        return;
    }
    esp_timer_stop(push_ap_timer_);
    esp_timer_delete(push_ap_timer_);
    push_ap_timer_ = nullptr;
}

bool HouzzkitBleProvisioningService::ParseAndStoreMqttProfile(const std::string& mqtt_info) {
    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root(cJSON_Parse(mqtt_info.c_str()),
                                                         &cJSON_Delete);
    if (!cJSON_IsObject(root.get())) {
        return false;
    }

    MiniappServerProfile profile;
    profile.enabled = true;
    profile.source = "miniapp";
    profile.protocol = "mqtt";
    profile.endpoint = GetJsonString(root.get(), "endpoint");
    profile.client_id = GetJsonString(root.get(), "client_id");
    profile.username = GetJsonString(root.get(), "username");
    profile.password = GetJsonString(root.get(), "password");
    profile.publish_topic = GetJsonString(root.get(), "publish_topic");
    profile.keepalive = GetJsonInt(root.get(), "keepalive", 240);

    return callbacks_.on_save_server_profile != nullptr && callbacks_.on_save_server_profile(profile);
}

bool HouzzkitBleProvisioningService::HandleConfigHomeAssistant() {
    std::string encryption_key = proto_parse_.popString8();
    std::string noise_psk = proto_parse_.popString8();
    std::string ha_url = proto_parse_.popString8();
    std::string ha_api = proto_parse_.popString8();
    std::string ha_token = proto_parse_.popString8();
    std::string mcp_url = proto_parse_.popString8();
    std::string device_id = proto_parse_.popString8();

    Settings settings(kHaSettingsNamespace, true);
    settings.SetString(kHaEncryptionKey, encryption_key);
    settings.SetString(kHaNoisePskKey, noise_psk);
    settings.SetString(kHaUrlKey, ha_url);
    settings.SetString(kHaApiKey, ha_api);
    settings.SetString(kHaTokenKey, ha_token);
    settings.SetString(kHaMcpUrlKey, mcp_url);
    settings.SetString(kHaDeviceIdKey, device_id);

    proto_parse_.ProtoBegin(CMD_CONFIG_HOME_ASSISTANT).pushUint8(0).ProtoSend();
    return true;
}

bool HouzzkitBleProvisioningService::HandleDeviceSettings() {
    bool result = false;
    uint8_t setting_type = proto_parse_.popUint8();
    switch (setting_type) {
        case PROPERTY_MIC_ENABLED: {
            uint8_t mic_enabled = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetMicEnabled(mic_enabled == 1);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_MIC_ENABLED, mic_enabled == 1 ? 1 : 0);
            }
            break;
        }
        case PROPERTY_VOLUME: {
            uint8_t volume = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetVolume(volume);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_VOLUME, volume);
            }
            break;
        }
        case PROPERTY_CONTINUOUS_DIALOGUE: {
            uint8_t enabled = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetContinuousDialogue(enabled == 1);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_CONTINUOUS_DIALOGUE, enabled == 1 ? 1 : 0);
            }
            break;
        }
        case PROPERTY_VOICE_RESPONSE_SOUND: {
            uint8_t enabled = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetVoiceResponseSound(enabled == 1);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_VOICE_RESPONSE_SOUND, enabled == 1 ? 1 : 0);
            }
            break;
        }
        case PROPERTY_IDLE_SCREEN_OFF: {
            uint8_t enabled = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetIdleScreenOff(enabled == 1);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_IDLE_SCREEN_OFF, enabled == 1 ? 1 : 0);
            }
            break;
        }
        case PROPERTY_SLEEP_MODE: {
            uint8_t enabled = proto_parse_.popUint8();
            result = HouzzkitBleDeviceSettings::SetSleepMode(enabled == 1);
            if (result) {
                NotifyPropertyUpdateUint8(PROPERTY_SLEEP_MODE, enabled == 1 ? 1 : 0);
            }
            break;
        }
        case PROPERTY_SLEEP_MODE_TIME_INTERVAL: {
            uint32_t time_interval = proto_parse_.popUint32();
            result = HouzzkitBleDeviceSettings::SetSleepModeTimeInterval(time_interval);
            if (result) {
                NotifyPropertyUpdateUint32(PROPERTY_SLEEP_MODE_TIME_INTERVAL, time_interval);
            }
            break;
        }
        case PROPERTY_DEVICE_NAME: {
            std::string device_id = proto_parse_.popString8();
            std::string device_name = proto_parse_.popString8();
            (void)device_id;
            result = HouzzkitBleDeviceSettings::SetDeviceName(device_name);
            break;
        }
        default:
            break;
    }

    proto_parse_.ProtoBegin(CMD_DEVICE_SETTINGS).pushUint8(result ? 0 : 1).ProtoSend();
    return true;
}

bool HouzzkitBleProvisioningService::HandleOtaUpdate() {
    std::string url = proto_parse_.popString8();
    std::string version = proto_parse_.popString8();
    if (ota_in_progress_) {
        proto_parse_.ProtoBegin(CMD_OTA_UPDATE).pushUint8(1).ProtoSend();
        return true;
    }

    ota_in_progress_ = true;
    ota_progress_ = 0;
    ota_recent_read_ = 0;
    proto_parse_.ProtoBegin(CMD_OTA_UPDATE).pushUint8(0).ProtoSend();
    StartOtaTask(url, version);
    return true;
}

bool HouzzkitBleProvisioningService::HandleOtaProgress() {
    proto_parse_.ProtoBegin(CMD_OTA_PROGRESS).pushUint8(0).ProtoSend();
    if (ota_in_progress_) {
        NotifyOtaProgress(ota_progress_, ota_recent_read_);
    }
    return true;
}

void HouzzkitBleProvisioningService::NotifyPropertyUpdateUint8(uint8_t property, uint8_t value) {
    proto_parse_.ProtoBegin(CMD_SET_DEVICE_PROPERTY).pushUint8(property).pushUint8(value).ProtoSend();
}

void HouzzkitBleProvisioningService::NotifyPropertyUpdateUint32(uint8_t property, uint32_t value) {
    proto_parse_.ProtoBegin(CMD_SET_DEVICE_PROPERTY).pushUint8(property).pushUint32(value).ProtoSend();
}

void HouzzkitBleProvisioningService::NotifyOtaProgress(uint8_t progress, uint16_t recent_read) {
    proto_parse_.ProtoBegin(CMD_OTA_PROGRESS).pushUint8(progress).pushUint16(recent_read).ProtoSend();
}

void HouzzkitBleProvisioningService::StartOtaTask(const std::string& url, const std::string& version) {
    struct OtaTaskContext {
        HouzzkitBleProvisioningService* self;
        std::string url;
        std::string version;
    };

    auto* context = new OtaTaskContext{this, url, version};
    xTaskCreate(
        [](void* arg) {
            std::unique_ptr<OtaTaskContext> context(static_cast<OtaTaskContext*>(arg));
            bool success = Application::GetInstance().UpgradeFirmware(
                context->url, context->version,
                [service = context->self](int progress, size_t speed) {
                    std::lock_guard<std::mutex> lock(service->proto_mutex_);
                    service->ota_progress_ = static_cast<uint8_t>(std::clamp(progress, 0, 100));
                    service->ota_recent_read_ =
                        static_cast<uint16_t>(std::min<size_t>(speed, 0xFFFF));
                    service->NotifyOtaProgress(service->ota_progress_, service->ota_recent_read_);
                });
            if (!success) {
                std::lock_guard<std::mutex> lock(context->self->proto_mutex_);
                context->self->ota_in_progress_ = false;
                context->self->ota_progress_ = 0;
                context->self->ota_recent_read_ = 0;
            }
            vTaskDelete(nullptr);
        },
        "hk_ble_ota", 8192, context, 5, nullptr);
}

void HouzzkitBleProvisioningService::RegisterProto() {
    proto_callback_map_[CMD_UPDATE_TOKEN] = [this]() {
        std::string token = proto_parse_.popString8();
        if (!proto_parse_.IsConfiguringWifi()) {
            proto_parse_.ProtoBegin(CMD_UPDATE_TOKEN).pushUint8(1).ProtoSend();
            return true;
        }
        proto_parse_.ProtoBegin(CMD_UPDATE_TOKEN)
            .pushUint8(proto_parse_.UpdateClientToken(token) ? 0 : 2)
            .ProtoSend();
        return true;
    };

    proto_callback_map_[CMD_GET_DEVICE_INFO] = [this]() {
        auto snapshot = HouzzkitBleDeviceSettings::Load();
        proto_parse_.ProtoBegin(CMD_GET_DEVICE_INFO)
            .pushUint8(0)
            .pushString8(SystemInfo::GetMacAddress())
            .pushString8(snapshot.device_name)
            .pushString8(esp_app_get_description()->version)
            .pushUint8(snapshot.volume)
            .pushUint8(snapshot.mic_enabled ? 1 : 0)
            .pushUint8(snapshot.continuous_dialogue ? 1 : 0)
            .pushUint8(snapshot.voice_response_sound ? 1 : 0)
            .pushUint8(snapshot.idle_screen_off ? 1 : 0)
            .pushUint8(snapshot.sleep_mode ? 1 : 0)
            .pushUint32(snapshot.sleep_mode_time_interval)
            .ProtoSend();
        return true;
    };

    proto_callback_map_[CMD_PUSH_ACCESS_POINTS] = [this]() {
        PushAccessPoints();
        proto_parse_.ProtoBegin(CMD_PUSH_ACCESS_POINTS).pushUint8(0).ProtoSend();
        return true;
    };

    proto_callback_map_[CMD_CONNECT_WIFI] = [this]() {
        StopPushAccessPoints();
        std::string ssid = proto_parse_.popString8();
        std::string password = proto_parse_.popString8();
        bool success = callbacks_.on_connect_wifi != nullptr &&
                       callbacks_.on_connect_wifi(ssid, password);
        if (success) {
            auto app_desc = esp_app_get_description();
            proto_parse_.ProtoBegin(CMD_CONNECT_WIFI)
                .pushUint8(0)
                .pushString8(HouzzkitBleIdentity::GetBluetoothMacAddress())
                .pushString8(SystemInfo::GetMacAddress())
                .pushString8(HouzzkitBleIdentity::GetProvisioningDeviceName())
                .pushString8(app_desc->version)
                .ProtoSend();
        } else {
            proto_parse_.ProtoBegin(CMD_CONNECT_WIFI).pushUint8(1).ProtoSend();
        }
        return true;
    };

    proto_callback_map_[CMD_CONFIG_WEBSOCKET] = [this]() {
        std::string ws_url = proto_parse_.popString16();
        std::string ws_token = proto_parse_.popString8();
        std::string http_url = proto_parse_.popString8();
        std::string mqtt_info = proto_parse_.popString16();
        (void)ws_url;
        (void)ws_token;
        (void)http_url;

        bool success = ParseAndStoreMqttProfile(mqtt_info);
        if (success) {
            proto_parse_.SetConfiguredWifi();
        }
        proto_parse_.ProtoBegin(CMD_CONFIG_WEBSOCKET).pushUint8(success ? 0 : 1).ProtoSend();
        if (success) {
            ScheduleRestartForMiniappReconnect();
        }
        return true;
    };

    proto_callback_map_[CMD_CONFIG_HOME_ASSISTANT] = [this]() {
        return HandleConfigHomeAssistant();
    };

    proto_callback_map_[CMD_OTA_UPDATE] = [this]() {
        return HandleOtaUpdate();
    };

    proto_callback_map_[CMD_OTA_PROGRESS] = [this]() {
        return HandleOtaProgress();
    };

    proto_callback_map_[CMD_DEVICE_SETTINGS] = [this]() {
        return HandleDeviceSettings();
    };
}
