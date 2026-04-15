#include "houzzkit_ble_device_settings.h"

#include <algorithm>

#include "audio_codec.h"
#include "board.h"
#include "houzzkit_ble_identity.h"
#include "settings.h"

namespace {

constexpr char kDeviceSettingsNamespace[] = "miniapp_ble";
constexpr char kDeviceNameKey[] = "device_name";
constexpr char kMicEnabledKey[] = "mic_enabled";
constexpr char kContinuousDialogueKey[] = "continuous_dialogue";
constexpr char kVoiceResponseSoundKey[] = "voice_response_sound";
constexpr char kIdleScreenOffKey[] = "idle_screen_off";
constexpr char kSleepModeTimeIntervalKey[] = "sleep_time";

uint8_t ClampVolume(uint8_t volume) {
    return std::min<uint8_t>(volume, 100);
}

}  // namespace

HouzzkitBleDeviceSettingsSnapshot HouzzkitBleDeviceSettings::Load() {
    HouzzkitBleDeviceSettingsSnapshot snapshot;
    Settings device_settings(kDeviceSettingsNamespace, false);
    Settings wifi_settings("wifi", false);

    snapshot.device_name = device_settings.GetString(
        kDeviceNameKey, HouzzkitBleIdentity::GetProvisioningDeviceName());
    snapshot.mic_enabled = device_settings.GetBool(kMicEnabledKey, true);
    snapshot.continuous_dialogue = device_settings.GetBool(kContinuousDialogueKey, true);
    snapshot.voice_response_sound = device_settings.GetBool(kVoiceResponseSoundKey, false);
    snapshot.idle_screen_off = device_settings.GetBool(kIdleScreenOffKey, false);
    snapshot.sleep_mode = wifi_settings.GetBool("sleep_mode", true);
    snapshot.sleep_mode_time_interval = static_cast<uint32_t>(device_settings.GetInt(
        kSleepModeTimeIntervalKey, HouzzkitBleIdentity::GetDefaultSleepModeTimeInterval()));

    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec != nullptr) {
        snapshot.volume = ClampVolume(static_cast<uint8_t>(codec->output_volume()));
    }
    return snapshot;
}

bool HouzzkitBleDeviceSettings::SetMicEnabled(bool enabled) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetBool(kMicEnabledKey, enabled);

    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec != nullptr) {
        codec->EnableInput(enabled);
    }
    return true;
}

bool HouzzkitBleDeviceSettings::SetVolume(uint8_t volume) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec == nullptr) {
        return false;
    }

    codec->SetOutputVolume(ClampVolume(volume));
    return true;
}

bool HouzzkitBleDeviceSettings::SetContinuousDialogue(bool enabled) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetBool(kContinuousDialogueKey, enabled);
    return true;
}

bool HouzzkitBleDeviceSettings::SetVoiceResponseSound(bool enabled) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetBool(kVoiceResponseSoundKey, enabled);
    return true;
}

bool HouzzkitBleDeviceSettings::SetIdleScreenOff(bool enabled) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetBool(kIdleScreenOffKey, enabled);
    return true;
}

bool HouzzkitBleDeviceSettings::SetSleepMode(bool enabled) {
    Settings settings("wifi", true);
    settings.SetBool("sleep_mode", enabled);
    return true;
}

bool HouzzkitBleDeviceSettings::SetSleepModeTimeInterval(uint32_t time_interval) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetInt(kSleepModeTimeIntervalKey, static_cast<int32_t>(time_interval));
    return true;
}

bool HouzzkitBleDeviceSettings::SetDeviceName(const std::string& device_name) {
    Settings settings(kDeviceSettingsNamespace, true);
    settings.SetString(kDeviceNameKey, device_name);
    return true;
}
