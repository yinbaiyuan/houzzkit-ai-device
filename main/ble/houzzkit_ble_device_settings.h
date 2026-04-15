#ifndef HOUZZKIT_BLE_DEVICE_SETTINGS_H_
#define HOUZZKIT_BLE_DEVICE_SETTINGS_H_

#include <cstdint>
#include <string>

enum HouzzkitBleDeviceProperty : uint8_t {
    PROPERTY_MIC_ENABLED = 0,
    PROPERTY_VOLUME = 1,
    PROPERTY_CONTINUOUS_DIALOGUE = 2,
    PROPERTY_VOICE_RESPONSE_SOUND = 3,
    PROPERTY_IDLE_SCREEN_OFF = 4,
    PROPERTY_SLEEP_MODE = 5,
    PROPERTY_SLEEP_MODE_TIME_INTERVAL = 6,
    PROPERTY_DEVICE_NAME = 100,
};

struct HouzzkitBleDeviceSettingsSnapshot {
    std::string device_name;
    uint8_t volume = 70;
    bool mic_enabled = true;
    bool continuous_dialogue = true;
    bool voice_response_sound = false;
    bool idle_screen_off = false;
    bool sleep_mode = true;
    uint32_t sleep_mode_time_interval = 0;
};

class HouzzkitBleDeviceSettings {
public:
    static HouzzkitBleDeviceSettingsSnapshot Load();

    static bool SetMicEnabled(bool enabled);
    static bool SetVolume(uint8_t volume);
    static bool SetContinuousDialogue(bool enabled);
    static bool SetVoiceResponseSound(bool enabled);
    static bool SetIdleScreenOff(bool enabled);
    static bool SetSleepMode(bool enabled);
    static bool SetSleepModeTimeInterval(uint32_t time_interval);
    static bool SetDeviceName(const std::string& device_name);
};

#endif  // HOUZZKIT_BLE_DEVICE_SETTINGS_H_
