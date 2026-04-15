#ifndef HOUZZKIT_BLE_PROVISIONING_SERVICE_H_
#define HOUZZKIT_BLE_PROVISIONING_SERVICE_H_

#include <functional>
#include <map>
#include <mutex>
#include <string>

#include <NimBLEDevice.h>
#include <esp_timer.h>

#include "houzzkit_proto_parse.h"
#include "miniapp_server_profile_store.h"

struct HouzzkitBleProvisioningCallbacks {
    std::function<bool(const std::string& ssid, const std::string& password)> on_connect_wifi;
    std::function<bool(const MiniappServerProfile& profile)> on_save_server_profile;
};

class HouzzkitBleProvisioningService : public NimBLEServerCallbacks,
                                       public NimBLECharacteristicCallbacks,
                                       public HouzzkitProtoParseCallbacks {
public:
    HouzzkitBleProvisioningService();
    ~HouzzkitBleProvisioningService() override;

    bool Start(const std::string& device_name, bool enable_config_service = false);
    void Stop();
    bool IsRunning() const { return running_; }

    void SetCallbacks(const HouzzkitBleProvisioningCallbacks& callbacks);
    void BeginProvisioningSession(bool erase_token = false);

    void onConnect(NimBLEServer* server, NimBLEConnInfo& conn_info) override;
    void onDisconnect(NimBLEServer* server, NimBLEConnInfo& conn_info, int reason) override;
    void onMTUChange(uint16_t mtu, NimBLEConnInfo& conn_info) override;
    void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& conn_info) override;

    void OnProtoParseComplete(uint8_t cmd, const uint8_t* payload, uint16_t length) override;
    void OnProtoParseSend(uint8_t cmd, const uint8_t* payload, uint16_t length) override;

private:
    using CommandHandler = std::function<bool()>;

    void RegisterProto();
    void ScheduleRestartForMiniappReconnect();
    void SendData(const uint8_t* data, size_t length);
    void ReceiveData(const std::string& data);
    void PushAccessPoints();
    void StopPushAccessPoints();
    bool ParseAndStoreMqttProfile(const std::string& mqtt_info);
    bool HandleConfigHomeAssistant();
    bool HandleDeviceSettings();
    bool HandleOtaUpdate();
    bool HandleOtaProgress();
    void NotifyPropertyUpdateUint8(uint8_t property, uint8_t value);
    void NotifyPropertyUpdateUint32(uint8_t property, uint32_t value);
    void NotifyOtaProgress(uint8_t progress, uint16_t recent_read);
    void StartOtaTask(const std::string& url, const std::string& version);

    HouzzkitProtoParse proto_parse_;
    std::map<uint8_t, CommandHandler> proto_callback_map_;
    HouzzkitBleProvisioningCallbacks callbacks_;
    std::mutex proto_mutex_;
    esp_timer_handle_t push_ap_timer_ = nullptr;

    NimBLEServer* ble_server_ = nullptr;
    NimBLEService* ble_service_ = nullptr;
    NimBLECharacteristic* ble_tx_characteristic_ = nullptr;
    NimBLECharacteristic* ble_rx_characteristic_ = nullptr;
    uint16_t connected_conn_handle_ = BLE_HS_CONN_HANDLE_NONE;
    std::string device_name_;
    bool enable_config_service_ = false;
    bool restart_scheduled_ = false;
    bool ota_in_progress_ = false;
    uint8_t ota_progress_ = 0;
    uint16_t ota_recent_read_ = 0;
    bool running_ = false;
};

#endif  // HOUZZKIT_BLE_PROVISIONING_SERVICE_H_
