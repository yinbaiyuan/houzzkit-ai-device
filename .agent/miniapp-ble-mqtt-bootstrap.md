# Miniapp BLE Provisioning And MQTT Bootstrap

This ExecPlan is a live document. It must stay current with the work in `e:\GITPROJECT\houzzkit-ai` and follow `.agent/PLANS.md`.

## Purpose / Big Picture

This work lets the `zhengchen-1.54tft-wifi` device finish onboarding entirely from the miniapp. The device should accept Wi-Fi credentials over BLE, accept a miniapp-provided MQTT server profile, skip the existing OTA/assets bootstrap path, and only connect to the miniapp MQTT server. A user can observe success when the device enters Wi-Fi config mode, the miniapp discovers the BLE service, Wi-Fi credentials are accepted, and after the MQTT profile is sent the device starts MQTT without calling `CheckAssetsVersion()` or `Ota::CheckVersion()`.

## Progress

- [x] (2026-04-15 14:10 +08:00) Mapped the current startup path in `main/application.cc` and confirmed that `ActivationTask()` currently calls `CheckAssetsVersion()`, `CheckNewVersion()`, and `InitializeProtocol()`.
- [x] (2026-04-15 14:25 +08:00) Audited the old repository BLE protocol implementation in `houzzkit-ai-old-version/main/ble/*` and identified the compatibility surface to keep.
- [x] (2026-04-15 17:05 +08:00) Added isolated BLE protocol, BLE provisioning service, coordinator, profile store, resolver, and bootstrap gate modules under `main/ble/` and `main/provisioning/`.
- [x] (2026-04-15 17:20 +08:00) Wired the new modules into `main/Kconfig.projbuild`, `main/CMakeLists.txt`, `main/idf_component.yml`, and `main/application.cc` with thin integration changes only.
- [x] (2026-04-15 17:55 +08:00) Built `zhengchen-1.54tft-wifi` for `esp32s3` on ESP-IDF 5.5.4 with the miniapp bootstrap path enabled.
- [x] (2026-04-15 18:40 +08:00) Fixed the runtime entry path so pure Houzzkit BLE mode emits `WifiConfigModeEnter`, shows a visible miniapp provisioning hint, and hands Wi-Fi credentials back to `WifiManager::StartStation()` after BLE validation.
- [x] (2026-04-15 19:35 +08:00) Restored old-project miniapp identity compatibility by advertising the legacy `HOUZZkit-XXXX` device name pattern, returning legacy-style device info fields, and restoring the BLE-vs-WiFi MAC ordering in the Wi-Fi connect response.
- [x] (2026-04-15 20:05 +08:00) Realigned BLE advertising startup with the old `BLEManager::start()` flow by keeping the legacy `0xFF h z k t d + version` payload in advertisement data, enabling scan response, and toggling the config-service UUID through the advertising instance on each start.
- [x] (2026-04-15 20:35 +08:00) Audited the miniapp discovery code and updated the coordinator so the BLE service stays alive after Wi-Fi/profile handoff instead of being stopped on `Connected` or `WifiConfigModeExit`.
- [x] (2026-04-15 21:00 +08:00) Matched the old miniapp reconnect expectation by simulating a BLE drop-and-restart after `CMD_CONFIG_WEBSOCKET` succeeds, instead of forcing a real device reboot.
- [x] (2026-04-15 21:20 +08:00) Fixed pure-BLE SSID enumeration and connect preconditions by lazily starting Wi-Fi STA before scans/connections and by returning empty AP lists instead of aborting when scan results are not ready.
- [x] (2026-04-15 22:40 +08:00) Added the remaining miniapp-facing BLE protocol handlers for device settings, Home Assistant payload storage, OTA start, and OTA progress notifications, while keeping runtime changes isolated in new helper modules.

## Surprises & Discoveries

- Observation: The current reset flow already erases all NVS namespaces.
  Evidence: `main/boards/common/system_reset.cc` calls `nvs_flash_erase()`, so miniapp BLE tokens and `miniapp_server_profile` will be cleared automatically.
- Observation: The current `WifiManager::StartStation()` stops config AP and emits `ConfigModeExit`, which gives us a clean handoff point without modifying `WifiBoard`.
  Evidence: `managed_components/78__esp-wifi-connect/wifi_manager.cc` stops `config_ap_` and emits `WifiEvent::ConfigModeExit` before station startup.
- Observation: The current `WifiConfigurationAp` helper is not exposed as a singleton in this repository, so the BLE provisioning path cannot safely call the old `GetInstance()` flow.
  Evidence: `managed_components/78__esp-wifi-connect/include/wifi_configuration_ap.h` only exposes instance methods, and compilation failed when the first implementation assumed an old singleton API.
- Observation: Pure Houzzkit BLE provisioning did not start advertising because `WifiBoard::StartWifiConfigMode()` only emitted `WifiConfigModeEnter` indirectly through Hotspot or BluFi paths.
  Evidence: `main/boards/common/wifi_board.cc` only forwarded `WifiEvent::ConfigModeEnter` from `WifiManager`; with `CONFIG_USE_HOUZZKIT_BLE_WIFI_PROVISIONING=y` and Hotspot/BluFi disabled, the coordinator never saw a config-mode enter event.
- Observation: Saving BLE-provisioned credentials did not reliably trigger a real station reconnect on the pure BLE path.
  Evidence: `main/ble/houzzkit_ble_provisioning_coordinator.cc` called `WifiManager::StopConfigAp()` after `SsidManager::AddSsid()`, but when no config AP had been started that call was a no-op and `WifiBoard::TryWifiConnect()` was never re-entered.
- Observation: The old miniapp does not use the compile-time board name for BLE discovery; it expects the legacy runtime naming pattern `HOUZZkit-XXXX`.
  Evidence: `houzzkit-ai-old-version/main/application.cc` calls `BLEManager::GetInstance().start(board.getDeviceName())`, and `houzzkit-ai-old-version/main/boards/common/wifi_board.cc` builds that name as `HOUZZkit-` plus the last two Wi-Fi MAC bytes.
- Observation: The old miniapp payload contract expects more than the trimmed three-field `CMD_GET_DEVICE_INFO` response.
  Evidence: `houzzkit-ai-old-version/main/ble/ble_manager.cc` appends volume, mic, dialogue, response-sound, idle-screen, sleep-mode, and sleep-window fields after the MAC/name/version tuple.
- Observation: The old miniapp BLE discovery path also depends on a custom manufacturer-style payload and scan-response behavior, not just the advertised device name.
  Evidence: `houzzkit-ai-old-version/main/ble/ble_manager.cc` builds `BLEAdvertisementData` with `{0x09, 0xFF, 'h', 'z', 'k', 't', 'd', major, minor, patch}`, calls `setAdvertisementData(...)`, and enables scan response before starting advertising.
- Observation: The current miniapp discovery page filters discovered speakers by both the `hzktd` advertisement prefix and the presence of the config-service UUID `2F8A7C3C-9B6E-3A5F-8D2C-7E1B4F6A9C3D`.
  Evidence: `miniprogram-ai/miniprogram/pages/bleDiscovery/bleDiscovery.ts` checks `ab2str(device.advertisData).substr(0, 5) === 'hzktd'` and requires `device.advertisServiceUUIDs` to include that UUID before adding the device to the list.
- Observation: The current miniapp no longer expects a full device reboot after Wi-Fi configuration; it specifically listens for a BLE disconnect and then retries `createBLEConnection(deviceId)` up to three times on the existing `deviceId`.
  Evidence: `miniprogram-ai/miniprogram/pages/bleConnect/bleConnect.ts` registers `wx.onBLEConnectionStateChange`, waits for `!state.connected`, then calls `retryConnect()` which directly reconnects to the same BLE `deviceId`.
- Observation: In the pure Houzzkit BLE path, the firmware enters config mode after stopping station mode, so direct `esp_wifi_scan_get_ap_num()` calls can abort with `ESP_ERR_WIFI_NOT_STARTED`.
  Evidence: `main/boards/common/wifi_board.cc` stops station before entering config mode, and the runtime crash showed `ESP_ERR_WIFI_NOT_STARTED` from `houzzkit_ble_provisioning_service.cc:GetCurrentAccessPoints()`.
- Observation: The miniapp only needs `CMD_OTA_PROGRESS` request-response as a status handshake; live OTA progress is consumed through the global unsolicited `CMD_OTA_PROGRESS` receiver.
  Evidence: `miniprogram-ai/miniprogram/pages/detail/detail.ts` calls command 22 and only checks the first status byte, while `handleCmdReceived(cmd===22)` separately handles ongoing progress notifications.
- Observation: The current scope still excludes ESPHome, so the Home Assistant BLE command can only be treated as a compatibility payload sink for now.
  Evidence: The project is intentionally not exposing ESPHome port/entity behavior on this branch, but the miniapp still sends command 20 during the device detail binding flow.

## Decision Log

- Decision: Keep the old miniapp command compatibility by reusing the legacy BLE service UUIDs, token validation flow, and `CMD_CONFIG_WEBSOCKET` payload shape, but only persist MQTT fields from that command.
  Rationale: This preserves miniapp compatibility while avoiding reintroducing websocket/http/home-assistant side effects.
  Date/Author: 2026-04-15 / Codex
- Decision: Disable startup OTA/assets fetching by bypassing the call sites in `Application`, instead of editing `Ota` internals.
  Rationale: This produces the lowest-conflict merge surface and preserves upstream classes for future syncs.
  Date/Author: 2026-04-15 / Codex
- Decision: Keep the BLE integration isolated, but replace the assumed `WifiConfigurationAp` singleton usage with direct `esp_wifi_*` scan/connect calls plus `SsidManager::AddSsid()`.
  Rationale: The managed Wi-Fi component in this repository does not expose the singleton API that existed in the old repository, and patching the managed component would create a larger merge surface.
  Date/Author: 2026-04-15 / Codex
- Decision: For pure Houzzkit BLE mode, emit `NetworkEvent::WifiConfigModeEnter` directly from `WifiBoard::StartWifiConfigMode()` and treat `in_config_mode_` as the source of truth for config-mode UI state.
  Rationale: The BLE coordinator is intentionally wired to board-level network events. Emitting one thin board-level event keeps the merge surface small while letting the rest of the BLE feature remain isolated in new files.
  Date/Author: 2026-04-15 / Codex
- Decision: After BLE Wi-Fi validation succeeds, transition to normal connectivity with `WifiManager::StartStation()` instead of `StopConfigAp()`.
  Rationale: `StartStation()` is the existing managed handoff that both stops config AP when needed and restarts the station path when AP mode was never active, which fixes the pure BLE case without editing managed components.
  Date/Author: 2026-04-15 / Codex
- Decision: Reintroduce the old miniapp-facing device identity through a dedicated new helper module instead of patching board base classes.
  Rationale: The current upstream board abstraction no longer exposes `getDeviceName()`, so a small isolated helper keeps the merge surface low while still restoring the exact legacy naming and BLE-MAC behavior that the miniapp expects.
  Date/Author: 2026-04-15 / Codex
- Decision: Mirror the old BLE advertising startup sequence inside the isolated provisioning service, including the custom advertisement payload and per-start config-service UUID toggling.
  Rationale: The miniapp appears to filter on over-the-air advertising structure, so reproducing the old sequence in the new isolated service is lower risk than trying to infer a looser compatibility contract.
  Date/Author: 2026-04-15 / Codex
- Decision: Keep the Houzzkit BLE service running after Wi-Fi and MQTT profile handoff instead of stopping it when the provisioning session finishes.
  Rationale: The current miniapp continues to rely on the BLE channel after discovery/configuration, so tearing down BLE on `Connected` or `WifiConfigModeExit` breaks later miniapp-device communication.
  Date/Author: 2026-04-15 / Codex
- Decision: Simulate the old restart contract by bouncing only the BLE stack after `CMD_CONFIG_WEBSOCKET` success, instead of rebooting the whole device or disconnecting earlier on `CMD_CONNECT_WIFI`.
  Rationale: The miniapp sends the MQTT profile over the same BLE session after Wi-Fi succeeds, so disconnecting on `CMD_CONNECT_WIFI` would break the flow. A post-response BLE bounce preserves the expected reconnect UX with minimal impact on the new no-reboot firmware path.
  Date/Author: 2026-04-15 / Codex
- Decision: Keep the BLE provisioning path self-sufficient by lazily starting Wi-Fi STA for AP scans and test connections, rather than routing pure-BLE mode through the managed config-AP subsystem.
  Rationale: This fixes the crash and keeps the integration low-conflict, while avoiding a larger behavioral merge with the hotspot provisioning implementation.
  Date/Author: 2026-04-15 / Codex
- Decision: Persist miniapp device settings in a new `miniapp_ble` namespace, while only applying the settings that already have a safe runtime hook in the current firmware (`audio` volume, codec input enable, and `wifi.sleep_mode`).
  Rationale: This keeps the compatibility surface for commands 30/31 without reintroducing the old ESPHome state model or rewriting unrelated runtime subsystems.
  Date/Author: 2026-04-15 / Codex
- Decision: Implement `CMD_CONFIG_HOME_ASSISTANT` as parse-and-store compatibility instead of attempting the old ESPHome registration POST flow.
  Rationale: The current branch explicitly excludes ESPHome, so returning a stable BLE response while storing the payload for future use is safer than pretending the old HA registration pipeline is fully active.
  Date/Author: 2026-04-15 / Codex
- Decision: Reuse `Application::UpgradeFirmware()` for `CMD_OTA_UPDATE`, adding only an optional progress callback so BLE OTA progress notifications can mirror the old protocol without duplicating firmware-update flow.
  Rationale: This preserves the existing upgrade UX and keeps OTA behavior centralized while still making command 21/22 usable from the miniapp.
  Date/Author: 2026-04-15 / Codex

## Outcomes & Retrospective

The compile-complete implementation exposed two runtime integration gaps on the target board. First, the device could enter Wi-Fi config mode from the UI, but the BLE coordinator never received the enter event on the pure Houzzkit path and the saved Wi-Fi credentials did not re-enter the managed station flow. Second, after the watchdog issue was fixed, the miniapp still could not discover the device because the BLE identity and device-info payload no longer matched the old repository contract. Both gaps are now patched, and the project still builds cleanly. The remaining work is board-side validation with the real miniapp and the `zhengchen-1.54tft-wifi` hardware.

## Context and Orientation

The current firmware entry flow lives in `main/application.cc`. After Wi-Fi connects, `Application::HandleNetworkConnectedEvent()` launches `ActivationTask()`. That task currently creates `Ota`, checks downloadable assets in `CheckAssetsVersion()`, checks firmware and server configuration in `CheckNewVersion()`, and finally picks MQTT or WebSocket in `InitializeProtocol()`. The Wi-Fi board integration is in `main/boards/common/wifi_board.cc`; it forwards `WifiManager` events to `Application` without exposing miniapp-specific behavior.

The new work adds isolated modules instead of modifying board classes. `main/ble/` will hold the BLE packet parser and BLE GATT service. `main/provisioning/` will hold persistent miniapp MQTT profile storage, logic that copies that profile into the existing `mqtt` settings namespace, and a bootstrap gate that waits for the miniapp profile when a provisioning session is still in progress.

## Plan of Work

First add a BLE parser compatible with the old miniapp packet format, including token-gated commands and 20-byte BLE chunking. Then add a BLE provisioning service that exposes the legacy service and characteristic UUIDs, reads access-point data from `WifiConfigurationAp`, handles Wi-Fi test/save, and parses the legacy server configuration command into an isolated `miniapp_server_profile` namespace.

Next add a coordinator that starts the BLE service on `WifiConfigModeEnter`, keeps it alive long enough to receive the MQTT profile after Wi-Fi credentials are supplied, and signals `Application` when a profile becomes available. Then add a bootstrap gate plus profile resolver so `Application` can skip assets/OTA startup work, wait for the miniapp MQTT profile when needed, and always initialize `MqttProtocol` from the saved miniapp profile.

## Concrete Steps

Work from `e:\GITPROJECT\houzzkit-ai`.

1. Add new files under `main/ble/` and `main/provisioning/`.
2. Update `main/Kconfig.projbuild` to add the miniapp BLE and bootstrap options, including a 30-second wait window.
3. Update `main/idf_component.yml` to add the NimBLE C++ wrapper dependency required by the isolated BLE service.
4. Update `main/CMakeLists.txt` to compile the new modules only when the feature flags require them.
5. Update `main/application.h` and `main/application.cc` to route network callbacks through the coordinator and replace `ActivationTask()` with `MiniappBootstrapTask()` when miniapp bootstrap is enabled.
6. Run `idf.py set-target esp32s3` and `idf.py -DBOARD_NAME=zhengchen-1.54tft-wifi build`.

## Validation and Acceptance

Compilation acceptance requires the `zhengchen-1.54tft-wifi` build to pass for `esp32s3`. Runtime acceptance requires these observable behaviors:

1. In Wi-Fi config mode, the miniapp can find the BLE service and send token, AP list, Wi-Fi credentials, and MQTT profile.
2. After Wi-Fi connects, the device does not call `CheckAssetsVersion()` or `Ota::CheckVersion()` on the miniapp bootstrap path.
3. If the MQTT profile is present, `MqttProtocol` starts from miniapp settings only.
4. If Wi-Fi is connected but the MQTT profile is missing, the device waits up to 30 seconds, stays off the default server path, and prompts the user to finish miniapp server setup.

## Idempotence and Recovery

The new store writes only to `miniapp_server_profile`, `ble`, and the existing `mqtt` namespace used by runtime MQTT startup. Re-running provisioning overwrites those keys safely. Full device reset already erases all NVS namespaces, so recovery is to repeat miniapp provisioning from scratch.

## Artifacts and Notes

Observed validation artifact:

    Working directory: E:\GITPROJECT\houzzkit-ai
    Environment: ESP-IDF 5.5.4 from C:\Espressif\frameworks\esp-idf-v5.5.4
    Command sequence:
      . C:\Espressif\frameworks\esp-idf-v5.5.4\export.ps1
      idf.py set-target esp32s3
      idf.py build
    Result:
      Project build complete.
      Generated E:/GITPROJECT/houzzkit-ai/build/xiaozhi.bin

Follow-up validation artifact after the runtime handoff fix:

    Working directory: E:\GITPROJECT\houzzkit-ai
    Environment: ESP-IDF 5.5.4 from C:\Espressif\frameworks\esp-idf-v5.5.4
    Command:
      . C:\Espressif\frameworks\esp-idf-v5.5.4\export.ps1
      idf.py build
    Result:
      Project build complete.
      Generated E:/GITPROJECT/houzzkit-ai/build/xiaozhi.bin

Compile fixes applied during validation:

    The first build failed because the old repository assumed `WifiConfigurationAp::GetInstance()` and a language string that do not exist here.
    The final implementation switched BLE AP list / Wi-Fi test connection to direct `esp_wifi_*` calls and rebuilt successfully.

## Interfaces and Dependencies

`main/ble/houzzkit_proto_parse.*` must expose a parser that accepts the old miniapp BLE frame layout and invokes callbacks when a full command is decoded.

`main/ble/houzzkit_ble_provisioning_service.*` must expose a class with `Start()`, `Stop()`, and `IsRunning()` so `Application` can keep BLE provisioning outside `WifiBoard`.

`main/ble/houzzkit_ble_provisioning_coordinator.*` must expose a class that consumes `NetworkEvent` notifications, performs Wi-Fi config / MQTT profile save callbacks, and signals when the profile is ready.

`main/provisioning/miniapp_server_profile_store.*` must persist and load the `miniapp_server_profile` namespace.

`main/provisioning/miniapp_server_profile_resolver.*` must copy a valid miniapp profile into the existing `mqtt` settings namespace expected by `main/protocols/mqtt_protocol.cc`.

`main/provisioning/miniapp_bootstrap_gate.*` must wait for a valid miniapp profile when a BLE provisioning session is still active.
