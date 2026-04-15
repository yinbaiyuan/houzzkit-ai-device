#include "houzzkit_ble_identity.h"

#include <cstdio>

#include <esp_mac.h>
#include <esp_wifi.h>

namespace {

constexpr char kHouzzkitDevicePrefix[] = "HOUZZkit";

std::string FormatMacAddress(esp_mac_type_t mac_type) {
    uint8_t mac[6] = {};
#if CONFIG_IDF_TARGET_ESP32P4
    if (mac_type == ESP_MAC_WIFI_STA) {
        ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    } else {
        return "";
    }
#else
    ESP_ERROR_CHECK(esp_read_mac(mac, mac_type));
#endif

    char mac_str[18];
    snprintf(mac_str, sizeof(mac_str), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2],
             mac[3], mac[4], mac[5]);
    return std::string(mac_str);
}

}  // namespace

namespace HouzzkitBleIdentity {

std::string GetProvisioningDeviceName() {
    uint8_t mac[6] = {};
#if CONFIG_IDF_TARGET_ESP32P4
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
#else
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
#endif

    char name[32];
    snprintf(name, sizeof(name), "%s-%02X%02X", kHouzzkitDevicePrefix, mac[4], mac[5]);
    return std::string(name);
}

std::string GetBluetoothMacAddress() {
#if CONFIG_IDF_TARGET_ESP32P4
    return FormatMacAddress(ESP_MAC_WIFI_STA);
#else
    return FormatMacAddress(ESP_MAC_BT);
#endif
}

uint32_t GetDefaultSleepModeTimeInterval() {
    return (22u << 24) | (0u << 16) | (7u << 8) | 0u;
}

}  // namespace HouzzkitBleIdentity
