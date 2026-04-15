#ifndef HOUZZKIT_PROTO_PARSE_H_
#define HOUZZKIT_PROTO_PARSE_H_

#include <string>
#include <vector>

#include "houzzkit_byte_protocol.h"

enum HouzzkitBleProtoCmd : uint8_t {
    CMD_GET_DEVICE_INFO = 1,
    CMD_PUSH_ACCESS_POINTS = 2,
    CMD_CONNECT_WIFI = 10,
    CMD_CONFIG_WEBSOCKET = 12,
    CMD_CONFIG_HOME_ASSISTANT = 20,
    CMD_OTA_UPDATE = 21,
    CMD_OTA_PROGRESS = 22,
    CMD_DEVICE_SETTINGS = 30,
    CMD_SET_DEVICE_PROPERTY = 31,
    CMD_UPDATE_TOKEN = 100,
};

class HouzzkitProtoParseCallbacks {
public:
    virtual ~HouzzkitProtoParseCallbacks() = default;
    virtual void OnProtoParseComplete(uint8_t cmd, const uint8_t* payload, uint16_t length) = 0;
    virtual void OnProtoParseSend(uint8_t cmd, const uint8_t* payload, uint16_t length) = 0;
};

class HouzzkitProtoParse : public HouzzkitByteProtocol<HouzzkitProtoParse> {
public:
    explicit HouzzkitProtoParse(size_t capacity = 512);

    HouzzkitProtoParse& ProtoBegin(uint8_t cmd);
    void Parse(const uint8_t* data, uint32_t length);
    void ProtoSend();

    void SetCallbacks(HouzzkitProtoParseCallbacks* callbacks) { callbacks_ = callbacks; }
    void SetConfiguringWifi(bool erase_token = false);
    void SetConfiguredWifi();
    bool IsConfiguringWifi() const { return is_configuring_wifi_; }
    bool UpdateClientToken(const std::string& token);

private:
    void ClearToken(bool erase);
    void InvertUint16(uint16_t* dst, const uint16_t* src);
    uint16_t Crc16Modbus(uint8_t* data, uint16_t data_length);
    void ProtoEnd();

    bool is_configuring_wifi_ = false;
    std::string client_token_;
    HouzzkitProtoParseCallbacks* callbacks_ = nullptr;
    std::vector<uint8_t> decode_vector_;
};

#endif  // HOUZZKIT_PROTO_PARSE_H_
