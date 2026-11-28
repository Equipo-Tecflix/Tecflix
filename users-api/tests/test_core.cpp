#include "test_support.hpp"

#include "users/BTreeIndex.hpp"
#include "users/FrameCodec.hpp"
#include "users/PageFile.hpp"
#include "users/UserValidation.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>

namespace tecflix::users {

TEST(UserIdTest, UsesExactLowercaseOpaqueRepresentation) {
    UserId id;
    for (std::size_t i = 0; i < id.bytes.size(); ++i)
        id.bytes[i] = static_cast<std::uint8_t>(i * 11);
    UserId decoded;
    EXPECT_EQ(id.toString().size(), 34u);
    EXPECT_TRUE(UserId::parse(id.toString(), decoded));
    EXPECT_EQ(decoded, id);
    EXPECT_FALSE(UserId::parse("U_00000000000000000000000000000000", decoded));
    EXPECT_FALSE(UserId::parse("u_0000000000000000000000000000000G", decoded));
}

TEST(FrameCodecTest, RoundTripsMaximumUserFieldsAndDelete) {
    User user;
    user.id.bytes[0] = 0x12;
    user.email = std::string(242, 'a') + "@example.com";
    user.nombre = std::string(100, 'n');
    user.cuotaBytes = 2ull * 1024ull * 1024ull * 1024ull;
    user.fechaRegistro = 1700000000;
    user.actualizadoEn = 1700000001;
    user.version = 7;
    DecodedFrame input;
    input.sequence = 42;
    input.operation = UserOperation::Update;
    input.id = user.id;
    input.user = user;
    const auto bytes = FrameCodec::encode(input);
    ASSERT_EQ(bytes.size(), 425u);
    DecodedFrame output;
    std::string error;
    ASSERT_TRUE(FrameCodec::decode(bytes, output, error)) << error;
    ASSERT_TRUE(output.user.has_value());
    EXPECT_EQ(output.sequence, input.sequence);
    EXPECT_EQ(output.operation, input.operation);
    EXPECT_EQ(output.user->id, user.id);
    EXPECT_EQ(output.user->email, user.email);
    EXPECT_EQ(output.user->nombre, user.nombre);
    EXPECT_EQ(output.user->version, user.version);

    DecodedFrame deletion;
    deletion.sequence = 43;
    deletion.operation = UserOperation::Delete;
    deletion.id = user.id;
    deletion.deletedAt = 1700000002;
    const auto deleteBytes = FrameCodec::encode(deletion);
    ASSERT_TRUE(FrameCodec::decode(deleteBytes, output, error)) << error;
    EXPECT_EQ(output.deletedAt, deletion.deletedAt);
}

TEST(FrameCodecTest, DetectsMutationOfEveryFrameByte) {
    User user;
    user.id.bytes[2] = 0x7f;
    user.email = "person@example.org";
    user.nombre = "Test User";
    DecodedFrame frame;
    frame.sequence = 1;
    frame.operation = UserOperation::Create;
    frame.id = user.id;
    frame.user = user;
    const auto original = FrameCodec::encode(frame);
    for (std::size_t i = 0; i < original.size(); ++i) {
        auto changed = original;
        changed[i] ^= 0x01;
        DecodedFrame decoded;
        std::string error;
        EXPECT_FALSE(FrameCodec::decode(changed, decoded, error)) << "byte=" << i;
    }
}

TEST(UserValidationTest, NormalizesEmailAndTrimsUtf8Name) {
    const auto result = validateAndNormalize({"Alice@Example.COM", "  María López  "});
    ASSERT_TRUE(result);
    EXPECT_EQ(result.normalized.email, "alice@example.com");
    EXPECT_EQ(result.normalized.nombre, "María López");
    EXPECT_TRUE(validateAndNormalize({"a@b", "x"}));
    EXPECT_EQ(validateAndNormalize({"a@@b", "x"}).error, ValidationError::InvalidEmail);
    EXPECT_EQ(validateAndNormalize({"a@b", " \t "}).error, ValidationError::InvalidName);
    EXPECT_EQ(validateAndNormalize({"a@b", std::string("\xc0\xaf", 2)}).error,
              ValidationError::InvalidName);
    EXPECT_EQ(validateAndNormalize({"a b@c", "x"}).error, ValidationError::InvalidEmail);
    EXPECT_FALSE(isValidStoredUser("ALICE@example.com", "Alice"));
}

TEST(PrometheusMetricsTest, RendersCountersGaugesAndEscapedHistogramLabels) {
    PrometheusMetrics metrics;
    metrics.increment("requests_total", {{"route", "/users"}});
    metrics.gauge("users_total", 2);
    metrics.observe("duration_seconds", 0.1, {{"route", "line\nbreak"}});
    const auto output = metrics.renderPrometheus();
    EXPECT_NE(output.find("requests_total{route=\"/users\"} 1"), std::string::npos);
    EXPECT_NE(output.find("users_total 2"), std::string::npos);
    EXPECT_NE(output.find("route=\"line\\nbreak\""), std::string::npos);
    EXPECT_NE(output.find("duration_seconds_count"), std::string::npos);
}

TEST(BTreeIndexTest, SplitsAtTheClassicalDegreeBoundaryAndReopens) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    PrometheusMetrics metrics;
    const auto path = directory.path() / "users.idx";
    {
        PageFile pages(fileSystem, path, true);
        BTreeIndex tree(pages, metrics, 8, true);
        for (std::uint64_t i = 0; i < 125; ++i) {
            UserId id;
            id.bytes[15] = static_cast<std::uint8_t>(i);
            id.bytes[14] = static_cast<std::uint8_t>(i >> 8);
            tree.insertOrAssign(id, i * 17);
        }
        EXPECT_EQ(pages.pageCount(), 2u);
        UserId extra;
        extra.bytes[0] = 1;
        extra.bytes[15] = 125;
        tree.insertOrAssign(extra, 9999);
        EXPECT_GE(pages.pageCount(), 4u);
        EXPECT_TRUE(tree.validate());
        pages.sync();
    }
    {
        PageFile reopened(fileSystem, path, false);
        BTreeIndex tree(reopened, metrics, 8);
        EXPECT_TRUE(tree.validate());
        UserId key;
        key.bytes[15] = 124;
        ASSERT_TRUE(tree.find(key).has_value());
        EXPECT_EQ(*tree.find(key), 124u * 17u);
    }
}

TEST(BTreeIndexTest, MatchesReferenceAfterOneHundredThousandRandomOperations) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    PrometheusMetrics metrics;
    const auto path = directory.path() / "users.idx";

    constexpr std::size_t kKeys = 50000;
    std::mt19937_64 random(0x54ecf11u);
    std::vector<UserId> keys;
    keys.reserve(kKeys);
    for (std::size_t i = 0; i < kKeys; ++i) {
        UserId key;
        key.bytes[0] = static_cast<std::uint8_t>(i >> 24);
        key.bytes[1] = static_cast<std::uint8_t>(i >> 16);
        key.bytes[2] = static_cast<std::uint8_t>(i >> 8);
        key.bytes[3] = static_cast<std::uint8_t>(i);
        const auto noise = random();
        for (std::size_t j = 0; j < 8; ++j)
            key.bytes[8 + j] = static_cast<std::uint8_t>(noise >> (j * 8));
        keys.push_back(key);
    }
    std::shuffle(keys.begin(), keys.end(), random);

    std::map<UserId, std::uint64_t> reference;
    {
        PageFile pages(fileSystem, path, true);
        BTreeIndex tree(pages, metrics, 256, true);

        // 50 000 insertions.
        for (const auto& key : keys) {
            const auto offset = random() & 0x7fffffffffffffffull;
            reference.emplace(key, offset);
            tree.insertOrAssign(key, offset);
        }
        // 50 000 reassignments, for 100 000 operations in total. validate()
        // checks key order, per-node minimum/maximum key counts and uniform
        // leaf depth.
        for (std::size_t i = 0; i < kKeys; ++i) {
            const auto& key = keys[random() % kKeys];
            const auto offset = random() & 0x7fffffffffffffffull;
            reference[key] = offset;
            tree.insertOrAssign(key, offset);
        }
        ASSERT_TRUE(tree.validate());
        for (const auto& entry : reference) {
            const auto actual = tree.find(entry.first);
            ASSERT_TRUE(actual.has_value());
            EXPECT_EQ(*actual, entry.second);
        }
        pages.sync();
    }
    {
        // Reopening the persisted tree must expose the same mapping.
        PageFile reopened(fileSystem, path, false);
        BTreeIndex tree(reopened, metrics, 256);
        ASSERT_TRUE(tree.validate());
        for (const auto& entry : reference) {
            const auto actual = tree.find(entry.first);
            ASSERT_TRUE(actual.has_value());
            EXPECT_EQ(*actual, entry.second);
        }
    }
}

}  // namespace tecflix::users
