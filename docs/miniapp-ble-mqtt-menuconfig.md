# Miniapp BLE 配网与 MQTT Bootstrap 配置说明

这份说明用于记录如何在 `idf.py menuconfig` 中打开当前项目新增的小程序 BLE 配网与 MQTT Bootstrap 相关配置。

## 前置步骤

先切换芯片目标为 `esp32s3`，否则部分配置项不会显示：

```powershell
idf.py set-target esp32s3
idf.py menuconfig
```

## menuconfig 配置路径

### 1. 选择目标板卡

路径：

`Xiaozhi Assistant` -> `Board Type`

选择：

`郑晨科技1.54(WIFI)`

对应配置项：

`CONFIG_BOARD_TYPE_ZHENGCHEN_1_54TFT_WIFI`

### 2. 打开 Houzzkit BLE 配网

路径：

`Xiaozhi Assistant` -> `WiFi Configuration Method`

勾选：

`Houzzkit BLE`

对应配置项：

`CONFIG_USE_HOUZZKIT_BLE_WIFI_PROVISIONING`

### 3. 打开 Miniapp MQTT Bootstrap

路径：

`Xiaozhi Assistant`

勾选：

`Use Miniapp MQTT Bootstrap`

对应配置项：

`CONFIG_USE_MINIAPP_SERVER_BOOTSTRAP`

作用：

打开后，设备联网后不再走 `CheckAssetsVersion()` 和 `Ota::CheckVersion()` 取服务器配置，而是等待小程序下发 MQTT 配置，并直接使用该配置启动。

### 4. 设置等待 MQTT 配置的超时时间

路径：

`Xiaozhi Assistant`

修改：

`Miniapp MQTT profile wait timeout (ms)`

对应配置项：

`CONFIG_HOUZZKIT_BLE_PROVISIONING_DEFER_ACTIVATION_MS`

默认值：

`30000`

作用：

设备在 BLE 首配过程中，Wi-Fi 已连上但小程序的 MQTT 配置还没发到设备时，会最多等待这段时间。

### 5. 打开 NimBLE

路径：

`Component config` -> `Bluetooth`

启用：

`NimBLE`

对应配置项：

`CONFIG_BT_NIMBLE_ENABLED`

作用：

新增的 Houzzkit BLE 配网服务基于 NimBLE C++ 封装实现，需要这个底层蓝牙栈支持。

## 配置注意事项

- `Houzzkit BLE` 与 `Esp Blufi` 是互斥的，不要同时启用。
- 如果在 `menuconfig` 里找不到某个选项，可以按 `/` 输入配置名搜索，例如 `CONFIG_USE_MINIAPP_SERVER_BOOTSTRAP`。
- 以上配置主要用于 `zhengchen-1.54tft-wifi` 这条小程序首配路径。

## 保存后建议执行

完成 `menuconfig` 配置后，建议立即编译一次：

```powershell
idf.py -DBOARD_NAME=zhengchen-1.54tft-wifi build
```

如果环境中安装了多个 ESP-IDF 版本，建议确认当前使用的是满足仓库要求的 `ESP-IDF 5.5.2+`。
