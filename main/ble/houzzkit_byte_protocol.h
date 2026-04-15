#ifndef HOUZZKIT_BYTE_PROTOCOL_H_
#define HOUZZKIT_BYTE_PROTOCOL_H_

#include <stdint.h>
#include <stdlib.h>

#include <string>
#include <vector>

inline uint16_t HouzzkitGetUint16(const uint8_t* buffer) {
    return (uint16_t(buffer[0]) << 8) + uint16_t(buffer[1]);
}

template <typename T>
class HouzzkitByteProtocol {
private:
    const uint8_t* decode_buffer_ = nullptr;
    uint32_t decode_byte_pointer_ = 0;
    uint32_t decode_byte_size_ = 0;
    bool decode_error_ = false;

protected:
    std::vector<uint8_t> encode_vector_;

public:
    explicit HouzzkitByteProtocol(size_t capacity) { encode_vector_.reserve(capacity); }

    T& enBegin() {
        encode_vector_.clear();
        encode_vector_.reserve(32);
        return static_cast<T&>(*this);
    }

    T& pushUint8(uint8_t value) {
        encode_vector_.push_back(value);
        return static_cast<T&>(*this);
    }

    T& pushUint16(uint16_t value) {
        encode_vector_.push_back(value >> 8 & 0xFF);
        encode_vector_.push_back(value & 0xFF);
        return static_cast<T&>(*this);
    }

    T& pushUint32(uint32_t value) {
        encode_vector_.push_back(value >> 24 & 0xFF);
        encode_vector_.push_back(value >> 16 & 0xFF);
        encode_vector_.push_back(value >> 8 & 0xFF);
        encode_vector_.push_back(value & 0xFF);
        return static_cast<T&>(*this);
    }

    T& pushInt8(int8_t value) { return pushUint8(value); }

    T& pushString8(const std::string& value) {
        pushUint8(static_cast<uint8_t>(value.length()));
        encode_vector_.insert(encode_vector_.end(), value.begin(), value.end());
        return static_cast<T&>(*this);
    }

    T& pushString16(const std::string& value) {
        pushUint16(static_cast<uint16_t>(value.length()));
        encode_vector_.insert(encode_vector_.end(), value.begin(), value.end());
        return static_cast<T&>(*this);
    }

    void deBegin(const uint8_t* buffer, uint32_t size) {
        decode_buffer_ = buffer;
        decode_byte_size_ = size;
        decode_byte_pointer_ = 0;
        decode_error_ = false;
    }

    uint8_t popUint8(uint8_t default_value = 0) {
        if (decode_byte_pointer_ + 1 > decode_byte_size_) {
            return default_value;
        }
        return decode_buffer_[decode_byte_pointer_++];
    }

    uint16_t popUint16(uint16_t default_value = 0) {
        if (decode_byte_pointer_ + 2 > decode_byte_size_) {
            return default_value;
        }
        uint16_t result =
            (uint16_t(decode_buffer_[decode_byte_pointer_]) << 8) +
            uint16_t(decode_buffer_[decode_byte_pointer_ + 1]);
        decode_byte_pointer_ += 2;
        return result;
    }

    uint32_t popUint32(uint32_t default_value = 0) {
        if (decode_byte_pointer_ + 4 > decode_byte_size_) {
            return default_value;
        }
        uint32_t result =
            (uint32_t(decode_buffer_[decode_byte_pointer_]) << 24) +
            (uint32_t(decode_buffer_[decode_byte_pointer_ + 1]) << 16) +
            (uint32_t(decode_buffer_[decode_byte_pointer_ + 2]) << 8) +
            uint32_t(decode_buffer_[decode_byte_pointer_ + 3]);
        decode_byte_pointer_ += 4;
        return result;
    }

    int8_t popInt8(int8_t default_value = 0) { return static_cast<int8_t>(popUint8(default_value)); }

    std::string popString8(const std::string& default_value = "") {
        if (decode_byte_pointer_ + 1 > decode_byte_size_) {
            return default_value;
        }
        uint8_t length = popUint8();
        if (decode_byte_pointer_ + length > decode_byte_size_) {
            decode_error_ = true;
            return default_value;
        }
        std::string result(reinterpret_cast<const char*>(decode_buffer_ + decode_byte_pointer_),
                           length);
        decode_byte_pointer_ += length;
        return result;
    }

    std::string popString16(const std::string& default_value = "") {
        if (decode_byte_pointer_ + 2 > decode_byte_size_) {
            return default_value;
        }
        uint16_t length = popUint16();
        if (decode_byte_pointer_ + length > decode_byte_size_) {
            decode_error_ = true;
            return default_value;
        }
        std::string result(reinterpret_cast<const char*>(decode_buffer_ + decode_byte_pointer_),
                           length);
        decode_byte_pointer_ += length;
        return result;
    }

    bool decodeError() const { return decode_error_; }
};

#endif  // HOUZZKIT_BYTE_PROTOCOL_H_
