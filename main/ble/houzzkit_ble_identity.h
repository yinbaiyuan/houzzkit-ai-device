#ifndef HOUZZKIT_BLE_IDENTITY_H_
#define HOUZZKIT_BLE_IDENTITY_H_

#include <string>

namespace HouzzkitBleIdentity {

std::string GetProvisioningDeviceName();
std::string GetBluetoothMacAddress();
uint32_t GetDefaultSleepModeTimeInterval();

}  // namespace HouzzkitBleIdentity

#endif  // HOUZZKIT_BLE_IDENTITY_H_
