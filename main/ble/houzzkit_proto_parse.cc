#include "houzzkit_proto_parse.h"

#include <esp_log.h>

#include "settings.h"

namespace {

constexpr char kBleNamespace[] = "ble";
constexpr uint32_t kBleProtoMaxChunkSize = 20;

}  // namespace

HouzzkitProtoParse::HouzzkitProtoParse(size_t capacity)
    : HouzzkitByteProtocol<HouzzkitProtoParse>(capacity) {
    Settings settings(kBleNamespace);
    client_token_ = settings.GetString("token");
}

void HouzzkitProtoParse::InvertUint16(uint16_t* dst, const uint16_t* src) {
    uint16_t value = 0;
    for (uint8_t i = 0; i < 16; ++i) {
        if (src[0] & (1 << i)) {
            value |= 1 << (15 - i);
        }
    }
    dst[0] = value;
}

uint16_t HouzzkitProtoParse::Crc16Modbus(uint8_t* data, uint16_t data_length) {
    uint16_t crc = 0xFFFF;
    uint16_t poly = 0x8005;
    InvertUint16(&poly, &poly);
    while (data_length-- != 0) {
        crc ^= *(data++);
        for (uint8_t i = 0; i < 8; ++i) {
            crc = (crc & 0x01) ? (crc >> 1) ^ poly : (crc >> 1);
        }
    }
    uint16_t crc_temp = crc;
    return (crc >> 8 & 0x00FF) | (crc_temp << 8 & 0xFF00);
}

bool HouzzkitProtoParse::UpdateClientToken(const std::string& token) {
    if (token.size() != 32) {
        return false;
    }
    Settings settings(kBleNamespace, true);
    client_token_ = token;
    settings.SetString("token", client_token_);
    return true;
}

void HouzzkitProtoParse::ClearToken(bool erase) {
    client_token_.clear();
    if (erase) {
        Settings settings(kBleNamespace, true);
        settings.SetString("token", client_token_);
    }
}

void HouzzkitProtoParse::SetConfiguringWifi(bool erase_token) {
    is_configuring_wifi_ = true;
    ClearToken(erase_token);
}

void HouzzkitProtoParse::SetConfiguredWifi() {
    is_configuring_wifi_ = false;
}

HouzzkitProtoParse& HouzzkitProtoParse::ProtoBegin(uint8_t cmd) {
    enBegin();
    pushUint8(0);
    pushUint8(0);
    pushUint8(cmd);
    return *this;
}

void HouzzkitProtoParse::Parse(const uint8_t* data, uint32_t length) {
    decode_vector_.insert(decode_vector_.end(), data, data + length);
    if (decode_vector_.size() < 2) {
        return;
    }

    uint16_t payload_length = HouzzkitGetUint16(decode_vector_.data());
    if (payload_length + 2 > decode_vector_.size()) {
        return;
    }

    if (Crc16Modbus(decode_vector_.data() + 2, payload_length) == 0) {
        uint8_t cmd = decode_vector_.data()[2];
        if (cmd == CMD_UPDATE_TOKEN) {
            if (callbacks_ != nullptr) {
                callbacks_->OnProtoParseComplete(cmd, decode_vector_.data() + 3,
                                                 payload_length - 3);
            }
        } else {
            uint8_t token_length = decode_vector_.data()[3];
            if (token_length != 32) {
                ProtoBegin(cmd).pushUint8(2).ProtoSend();
            } else {
                std::string token(reinterpret_cast<const char*>(decode_vector_.data() + 4),
                                  token_length);
                if (token != client_token_) {
                    ESP_LOGE("HouzzkitProto", "Token validation failed");
                    ProtoBegin(cmd).pushUint8(1).ProtoSend();
                } else if (callbacks_ != nullptr) {
                    callbacks_->OnProtoParseComplete(cmd,
                                                     decode_vector_.data() + 4 + token_length,
                                                     payload_length - 4 - token_length);
                }
            }
        }
    }

    decode_vector_.clear();
}

void HouzzkitProtoParse::ProtoEnd() {
    pushUint16(0);
    uint32_t size = static_cast<uint32_t>(encode_vector_.size());
    uint8_t* data = encode_vector_.data();
    uint16_t crc = Crc16Modbus(data + 2, size - 4);
    data[size - 2] = (crc >> 8) & 0xFF;
    data[size - 1] = crc & 0xFF;
    data[0] = ((size - 2) >> 8) & 0xFF;
    data[1] = (size - 2) & 0xFF;
}

void HouzzkitProtoParse::ProtoSend() {
    ProtoEnd();
    if (callbacks_ == nullptr) {
        return;
    }

    uint32_t offset = 0;
    uint32_t remaining = static_cast<uint32_t>(encode_vector_.size());
    uint8_t* data = encode_vector_.data();
    while (remaining > 0) {
        uint32_t send_length =
            remaining > kBleProtoMaxChunkSize ? kBleProtoMaxChunkSize : remaining;
        remaining -= send_length;
        callbacks_->OnProtoParseSend(data[2], data + offset, send_length);
        offset += send_length;
    }
}
