#pragma once

#include "users/Types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tecflix::users {

struct DecodedFrame {
    std::uint64_t sequence = 0;
    UserOperation operation = UserOperation::Create;
    UserId id;
    std::optional<User> user;
    std::int64_t deletedAt = 0;
    std::uint32_t payloadLength = 0;
};

class FrameCodec {
public:
    static constexpr std::uint16_t kSchemaVersion = 1;
    static constexpr std::uint32_t kMaxPayloadLength = 1024;
    static constexpr std::size_t kFixedFrameBytes = 39;

    static std::uint32_t crc32(const std::uint8_t* data, std::size_t size);
    static std::vector<std::uint8_t> encode(const DecodedFrame& frame);
    static bool decode(const std::vector<std::uint8_t>& bytes, DecodedFrame& result,
                       std::string& error);
    static std::uint32_t readPayloadLength(const std::uint8_t* header);
};

}  // namespace tecflix::users
