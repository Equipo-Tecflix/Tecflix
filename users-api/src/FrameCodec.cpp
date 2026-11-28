#include "users/FrameCodec.hpp"

#include <limits>
#include <stdexcept>

namespace tecflix::users {
namespace {

constexpr std::size_t kHeaderBytes = 35;

void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

std::uint16_t get16(const std::uint8_t* bytes) {
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8);
}

std::uint32_t get32(const std::uint8_t* bytes) {
    std::uint32_t value = 0;
    for (unsigned int i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(bytes[i]) << (i * 8);
    return value;
}

std::uint64_t get64(const std::uint8_t* bytes) {
    std::uint64_t value = 0;
    for (unsigned int i = 0; i < 8; ++i)
        value |= static_cast<std::uint64_t>(bytes[i]) << (i * 8);
    return value;
}

bool validOperation(std::uint8_t operation) {
    return operation >= static_cast<std::uint8_t>(UserOperation::Create) &&
           operation <= static_cast<std::uint8_t>(UserOperation::Delete);
}

}  // namespace

std::uint32_t FrameCodec::crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

std::vector<std::uint8_t> FrameCodec::encode(const DecodedFrame& frame) {
    std::vector<std::uint8_t> payload;
    if (frame.operation == UserOperation::Delete) {
        put64(payload, static_cast<std::uint64_t>(frame.deletedAt));
    } else {
        if (!frame.user) throw std::invalid_argument("user payload is required");
        const auto& user = *frame.user;
        if (user.email.size() > std::numeric_limits<std::uint16_t>::max() ||
            user.nombre.size() > std::numeric_limits<std::uint16_t>::max())
            throw std::length_error("user text field is too long");
        put32(payload, user.version);
        put64(payload, static_cast<std::uint64_t>(user.fechaRegistro));
        put64(payload, static_cast<std::uint64_t>(user.actualizadoEn));
        put64(payload, user.cuotaBytes);
        put16(payload, static_cast<std::uint16_t>(user.email.size()));
        payload.insert(payload.end(), user.email.begin(), user.email.end());
        put16(payload, static_cast<std::uint16_t>(user.nombre.size()));
        payload.insert(payload.end(), user.nombre.begin(), user.nombre.end());
    }
    if (payload.size() > kMaxPayloadLength)
        throw std::length_error("frame payload exceeds 1024 bytes");

    std::vector<std::uint8_t> bytes;
    bytes.reserve(kHeaderBytes + payload.size() + 4);
    bytes.insert(bytes.end(), {'T', 'F', 'X', 'F'});
    put64(bytes, frame.sequence);
    bytes.push_back(static_cast<std::uint8_t>(frame.operation));
    put16(bytes, kSchemaVersion);
    bytes.insert(bytes.end(), frame.id.bytes.begin(), frame.id.bytes.end());
    put32(bytes, static_cast<std::uint32_t>(payload.size()));
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    put32(bytes, crc32(bytes.data(), bytes.size()));
    return bytes;
}

bool FrameCodec::decode(const std::vector<std::uint8_t>& bytes, DecodedFrame& result,
                        std::string& error) {
    if (bytes.size() < kFixedFrameBytes) {
        error = "frame_too_short";
        return false;
    }
    if (bytes[0] != 'T' || bytes[1] != 'F' || bytes[2] != 'X' || bytes[3] != 'F') {
        error = "invalid_magic";
        return false;
    }
    const auto operation = bytes[12];
    if (!validOperation(operation)) {
        error = "invalid_operation";
        return false;
    }
    if (get16(bytes.data() + 13) != kSchemaVersion) {
        error = "unsupported_schema";
        return false;
    }
    const std::uint32_t payloadLength = get32(bytes.data() + 31);
    if (payloadLength > kMaxPayloadLength) {
        error = "payload_too_large";
        return false;
    }
    if (bytes.size() != kHeaderBytes + payloadLength + 4) {
        error = "invalid_frame_length";
        return false;
    }
    const auto storedCrc = get32(bytes.data() + bytes.size() - 4);
    if (storedCrc != crc32(bytes.data(), bytes.size() - 4)) {
        error = "invalid_crc";
        return false;
    }

    DecodedFrame decoded;
    decoded.sequence = get64(bytes.data() + 4);
    decoded.operation = static_cast<UserOperation>(operation);
    decoded.payloadLength = payloadLength;
    for (std::size_t i = 0; i < decoded.id.bytes.size(); ++i)
        decoded.id.bytes[i] = bytes[15 + i];

    const auto* payload = bytes.data() + kHeaderBytes;
    if (decoded.operation == UserOperation::Delete) {
        if (payloadLength != 8) {
            error = "invalid_delete_payload";
            return false;
        }
        decoded.deletedAt = static_cast<std::int64_t>(get64(payload));
    } else {
        constexpr std::size_t kMinimumUserPayload = 34;
        if (payloadLength < kMinimumUserPayload) {
            error = "invalid_user_payload";
            return false;
        }
        std::size_t cursor = 0;
        User user;
        user.id = decoded.id;
        user.version = get32(payload + cursor);
        cursor += 4;
        user.fechaRegistro = static_cast<std::int64_t>(get64(payload + cursor));
        cursor += 8;
        user.actualizadoEn = static_cast<std::int64_t>(get64(payload + cursor));
        cursor += 8;
        user.cuotaBytes = get64(payload + cursor);
        cursor += 8;
        const auto emailLength = get16(payload + cursor);
        cursor += 2;
        if (emailLength > payloadLength - cursor ||
            cursor + emailLength + 2 > payloadLength) {
            error = "invalid_email_length";
            return false;
        }
        user.email.assign(reinterpret_cast<const char*>(payload + cursor), emailLength);
        cursor += emailLength;
        const auto nameLength = get16(payload + cursor);
        cursor += 2;
        if (nameLength != payloadLength - cursor) {
            error = "invalid_name_length";
            return false;
        }
        user.nombre.assign(reinterpret_cast<const char*>(payload + cursor), nameLength);
        decoded.user = std::move(user);
    }
    result = std::move(decoded);
    return true;
}

std::uint32_t FrameCodec::readPayloadLength(const std::uint8_t* header) {
    return get32(header + 31);
}

}  // namespace tecflix::users
