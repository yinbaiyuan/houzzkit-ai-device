#ifndef HOUZZKIT_BLE_PROVISIONING_COORDINATOR_H_
#define HOUZZKIT_BLE_PROVISIONING_COORDINATOR_H_

#include <functional>
#include <mutex>
#include <string>

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>

#include "board.h"
#include "houzzkit_ble_provisioning_service.h"

class HouzzkitBleProvisioningCoordinator {
public:
    HouzzkitBleProvisioningCoordinator();
    ~HouzzkitBleProvisioningCoordinator();

    void SetProfileReadyCallback(std::function<void()> callback);
    void HandleNetworkEvent(NetworkEvent event, const std::string& data);

    bool WaitForServerProfile(int timeout_ms) const;
    bool HasPendingProvisioningSession() const;

private:
    bool ConnectToWifi(const std::string& ssid, const std::string& password);
    bool SaveServerProfile(const MiniappServerProfile& profile);
    void EnsureBleServiceRunningLocked();

    mutable std::mutex mutex_;
    EventGroupHandle_t event_group_ = nullptr;
    HouzzkitBleProvisioningService ble_service_;
    std::function<void()> on_profile_ready_;
    bool session_active_ = false;
    bool profile_ready_ = false;
};

#endif  // HOUZZKIT_BLE_PROVISIONING_COORDINATOR_H_
