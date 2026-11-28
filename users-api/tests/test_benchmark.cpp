#include "test_support.hpp"

#include "users/FrameCodec.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace tecflix::users {
namespace {

std::vector<std::uint8_t> buildCreateOnlyLog(std::size_t userCount) {
    std::vector<std::uint8_t> log{'T', 'F', 'X', 'U', 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    log.reserve(16 + userCount * 128);
    for (std::size_t i = 0; i < userCount; ++i) {
        User user;
        user.id.bytes[0] = 0x5a;
        auto value = static_cast<std::uint64_t>(i);
        for (std::size_t byte = 0; byte < 8; ++byte) {
            user.id.bytes[15 - byte] = static_cast<std::uint8_t>(value & 0xff);
            value >>= 8;
        }
        user.email = "user" + std::to_string(i) + "@benchmark.example";
        user.nombre = "Benchmark User";
        user.cuotaBytes = 2ull * 1024ull * 1024ull * 1024ull;
        user.fechaRegistro = 1700000000;
        user.actualizadoEn = 1700000000;
        user.version = 1;

        DecodedFrame frame;
        frame.sequence = static_cast<std::uint64_t>(i) + 1;
        frame.operation = UserOperation::Create;
        frame.id = user.id;
        frame.user = user;
        const auto bytes = FrameCodec::encode(frame);
        log.insert(log.end(), bytes.begin(), bytes.end());
    }
    return log;
}

}  // namespace

// D23 requires recording startup (recovery) time with 10 000 and 100 000
// users. The benchmark is opt-in so the regular suite stays fast:
//   TECFLIX_USERS_BENCH=1 ctest -R UsersApiBenchmark --output-on-failure
TEST(UsersApiBenchmark, MeasuresStartupRecoveryWithTenThousandAndOneHundredThousandUsers) {
    if (std::getenv("TECFLIX_USERS_BENCH") == nullptr)
        GTEST_SKIP() << "set TECFLIX_USERS_BENCH=1 to run the startup-time benchmark";

    for (const std::size_t userCount : {std::size_t{10000}, std::size_t{100000}}) {
        test::TempDirectory directory;
        NativeFileSystem fileSystem;
        test::FixedClock clock;
        test::SequenceIdGenerator ids;
        PrometheusMetrics metrics;
        const auto log = buildCreateOnlyLog(userCount);
        test::writeFile(fileSystem, directory.path() / "users.dat", log);

        const auto started = std::chrono::steady_clock::now();
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto elapsed =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();

        std::cout << "[benchmark] users=" << userCount << " data_bytes=" << log.size()
                  << " startup_seconds=" << elapsed << '\n';
        EXPECT_TRUE(repository->ready());
        const auto probe =
            repository->findByEmail("user" + std::to_string(userCount - 1) + "@benchmark.example");
        EXPECT_EQ(probe.status, RepositoryStatus::Ok);
    }
}

}  // namespace tecflix::users
