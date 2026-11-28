#include "test_support.hpp"

#include "users/UserValidation.hpp"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

namespace tecflix::users {

TEST(UserRepositoryTest, ImplementsCreateDuplicateUpdateDeleteAndEmailReuse) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();

    auto created = repository->create({"alice@example.org", "Alice"});
    ASSERT_EQ(created.status, RepositoryStatus::Ok);
    ASSERT_TRUE(created.value);
    EXPECT_EQ(created.value->email, "alice@example.org");
    EXPECT_EQ(created.value->nombre, "Alice");
    EXPECT_EQ(created.value->version, 1u);
    EXPECT_EQ(created.value->cuotaBytes, 2ull * 1024ull * 1024ull * 1024ull);
    EXPECT_EQ(repository->create({"alice@example.org", "Other"}).status,
              RepositoryStatus::DuplicateEmail);

    auto updated = repository->update(created.value->id, {"alice@example.org", "Alicia"});
    ASSERT_EQ(updated.status, RepositoryStatus::Ok);
    ASSERT_TRUE(updated.value);
    EXPECT_EQ(updated.value->version, 2u);
    EXPECT_EQ(updated.value->nombre, "Alicia");
    const auto repeated = repository->update(created.value->id, {"alice@example.org", "Alicia"});
    ASSERT_EQ(repeated.status, RepositoryStatus::Ok);
    EXPECT_EQ(repeated.value->version, 2u);
    EXPECT_EQ(repository->findByEmail("alice@example.org").value->nombre, "Alicia");
    EXPECT_EQ(repository->erase(created.value->id), RepositoryStatus::Ok);
    EXPECT_EQ(repository->findById(created.value->id).status, RepositoryStatus::NotFound);
    EXPECT_EQ(repository->findByEmail("alice@example.org").status, RepositoryStatus::NotFound);

    const auto replacement = repository->create({"alice@example.org", "New account"});
    ASSERT_EQ(replacement.status, RepositoryStatus::Ok);
    EXPECT_NE(replacement.value->id, created.value->id);
}

TEST(NativeFileSystemTest, ReopenedDataLogAppendsFramesWithoutReplacingHeader) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    const auto dataPath = directory.path() / "users.dat";
    UserId userId;

    {
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto created = repository->create({"append@example.org", "Before"});
        ASSERT_EQ(created.status, RepositoryStatus::Ok);
        userId = created.value->id;
    }
    {
        // Opening and recovering leaves the POSIX descriptor's sequential
        // offset at its initial position; the next append must still use EOF.
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto updated =
            repository->update(userId, {"append@example.org", "After restart"});
        ASSERT_EQ(updated.status, RepositoryStatus::Ok);
    }

    const auto bytes = test::readFile(fileSystem, dataPath);
    ASSERT_GE(bytes.size(), 16u);
    EXPECT_EQ(std::string(bytes.begin(), bytes.begin() + 4), "TFXU");
    EXPECT_EQ(bytes[4], 1u);

    std::size_t offset = 16;
    for (std::uint64_t expectedSequence = 1; expectedSequence <= 2; ++expectedSequence) {
        ASSERT_LE(offset + 35, bytes.size());
        const auto payloadLength = FrameCodec::readPayloadLength(bytes.data() + offset);
        const auto frameLength = 35u + static_cast<std::size_t>(payloadLength) + 4u;
        ASSERT_LE(offset + frameLength, bytes.size());
        std::vector<std::uint8_t> encoded(
            bytes.begin() + static_cast<std::ptrdiff_t>(offset),
            bytes.begin() + static_cast<std::ptrdiff_t>(offset + frameLength));
        DecodedFrame frame;
        std::string error;
        ASSERT_TRUE(FrameCodec::decode(encoded, frame, error)) << error;
        EXPECT_EQ(frame.sequence, expectedSequence);
        EXPECT_EQ(frame.id, userId);
        offset += frameLength;
    }
    EXPECT_EQ(offset, bytes.size());

    auto recovered =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    recovered->start();
    const auto current = recovered->findById(userId);
    ASSERT_EQ(current.status, RepositoryStatus::Ok);
    EXPECT_EQ(current.value->nombre, "After restart");
    EXPECT_EQ(current.value->version, 2u);
}

TEST(UserRepositoryTest, RecoversEveryIncompleteFinalFramePrefix) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    const auto dataPath = directory.path() / "users.dat";
    UserId userId;
    std::uint64_t baselineSize = 0;
    std::vector<std::uint8_t> fullLog;
    {
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto created = repository->create({"before@example.org", "Before"});
        ASSERT_EQ(created.status, RepositoryStatus::Ok);
        userId = created.value->id;
    }
    {
        const auto baseline = test::readFile(fileSystem, dataPath);
        baselineSize = baseline.size();
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto updated = repository->update(userId, {"after@example.org", "After"});
        ASSERT_EQ(updated.status, RepositoryStatus::Ok);
    }
    fullLog = test::readFile(fileSystem, dataPath);
    ASSERT_GT(fullLog.size(), baselineSize);
    const auto updateLength = fullLog.size() - static_cast<std::size_t>(baselineSize);

    for (std::size_t prefix = 0; prefix < updateLength; ++prefix) {
        std::vector<std::uint8_t> partial(
            fullLog.begin(),
            fullLog.begin() + static_cast<std::ptrdiff_t>(baselineSize + prefix));
        try {
            test::writeFile(fileSystem, dataPath, partial);
        } catch (const std::exception& error) {
            FAIL() << "failed truncating test tail at " << prefix << ": " << error.what();
        }
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        try {
            repository->start();
        } catch (const std::exception& error) {
            FAIL() << "failed recovering test tail at " << prefix << ": " << error.what();
        }
        const auto recovered = repository->findById(userId);
        ASSERT_EQ(recovered.status, RepositoryStatus::Ok) << "tail bytes=" << prefix;
        EXPECT_EQ(recovered.value->email, "before@example.org") << "tail bytes=" << prefix;
        EXPECT_EQ(recovered.value->version, 1u) << "tail bytes=" << prefix;
        repository.reset();
    }

    test::writeFile(fileSystem, dataPath, fullLog);
    auto firstRebuild =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    firstRebuild->start();
    firstRebuild.reset();
    const auto firstIndex = test::readFile(fileSystem, directory.path() / "users.idx");
    auto secondRebuild =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    secondRebuild->start();
    secondRebuild.reset();
    EXPECT_EQ(test::readFile(fileSystem, directory.path() / "users.idx"), firstIndex);
}

TEST(UserRepositoryTest, RepairsCrcInvalidFinalFrameButNotInteriorCorruption) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    UserId userId;
    {
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        const auto created = repository->create({"tail@example.org", "Tail"});
        ASSERT_EQ(created.status, RepositoryStatus::Ok);
        userId = created.value->id;
    }
    auto bytes = test::readFile(fileSystem, directory.path() / "users.dat");
    bytes.back() ^= 0x01;
    test::writeFile(fileSystem, directory.path() / "users.dat", bytes);
    auto recovered =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    recovered->start();
    EXPECT_EQ(recovered->findById(userId).status, RepositoryStatus::NotFound);
}

TEST(UserRepositoryTest, RejectsCorruptionInsideTheCommittedLog) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    {
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        ASSERT_EQ(repository->create({"first@example.org", "First"}).status,
                  RepositoryStatus::Ok);
        const auto first = repository->findByEmail("first@example.org");
        ASSERT_EQ(first.status, RepositoryStatus::Ok);
        ASSERT_EQ(repository->create({"second@example.org", "Second"}).status,
                  RepositoryStatus::Ok);
    }
    auto bytes = test::readFile(fileSystem, directory.path() / "users.dat");
    const std::size_t firstFrameOffset = 16;
    const auto payloadLengthOffset = firstFrameOffset + 31;
    const std::uint32_t payloadLength =
        static_cast<std::uint32_t>(bytes[payloadLengthOffset]) |
        (static_cast<std::uint32_t>(bytes[payloadLengthOffset + 1]) << 8) |
        (static_cast<std::uint32_t>(bytes[payloadLengthOffset + 2]) << 16) |
        (static_cast<std::uint32_t>(bytes[payloadLengthOffset + 3]) << 24);
    const auto firstFrameLength = 35u + payloadLength + 4u;
    bytes[firstFrameOffset + firstFrameLength - 1] ^= 0x80;
    test::writeFile(fileSystem, directory.path() / "users.dat", bytes);

    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    EXPECT_THROW(repository->start(), std::runtime_error);
    EXPECT_FALSE(repository->ready());
}

TEST(UserRepositoryTest, DegradesAfterAppendOrFsyncFailureButPreservesReads) {
    test::TempDirectory directory;
    test::FaultInjectingFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    fileSystem.failSync = true;
    const auto failed = repository->create({"failed@example.org", "Failed"});
    EXPECT_EQ(failed.status, RepositoryStatus::Unavailable);
    EXPECT_TRUE(repository->degraded());
    EXPECT_EQ(repository->findByEmail("failed@example.org").status,
              RepositoryStatus::NotFound);
    EXPECT_EQ(repository->create({"again@example.org", "Again"}).status,
              RepositoryStatus::Unavailable);
}

TEST(UserRepositoryTest, EntersReadOnlyDegradedStateAfterAppendFailure) {
    test::TempDirectory directory;
    test::FaultInjectingFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    fileSystem.failAppend = true;
    EXPECT_EQ(repository->create({"append@example.org", "Append"}).status,
              RepositoryStatus::Unavailable);
    EXPECT_TRUE(repository->degraded());
    EXPECT_EQ(repository->findByEmail("append@example.org").status,
              RepositoryStatus::NotFound);
}

TEST(UserRepositoryTest, FatalIndexWriteAfterCommitIsReplayedOnRestart) {
    test::TempDirectory directory;
    test::FaultInjectingFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    {
        auto repository =
            test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
        repository->start();
        fileSystem.failWriteAt = true;
        EXPECT_THROW(repository->create({"committed@example.org", "Committed"}),
                     std::runtime_error);
        EXPECT_TRUE(repository->fatal());
    }
    fileSystem.failWriteAt = false;
    auto recovered =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    recovered->start();
    const auto user = recovered->findByEmail("committed@example.org");
    ASSERT_EQ(user.status, RepositoryStatus::Ok);
    EXPECT_EQ(user.value->nombre, "Committed");
}

TEST(UserRepositoryTest, SerializesConcurrentDuplicateRegistration) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    std::atomic<unsigned int> successes{0};
    std::atomic<unsigned int> duplicates{0};
    std::vector<std::thread> workers;
    for (unsigned int i = 0; i < 24; ++i) {
        workers.emplace_back([&] {
            const auto result = repository->create({"one@example.org", "One"});
            if (result.status == RepositoryStatus::Ok) ++successes;
            if (result.status == RepositoryStatus::DuplicateEmail) ++duplicates;
        });
    }
    for (auto& worker : workers) worker.join();
    EXPECT_EQ(successes.load(), 1u);
    EXPECT_EQ(duplicates.load(), 23u);
}

TEST(UserRepositoryTest, SupportsConcurrentReadersAndInterleavedWrites) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository = std::make_unique<UserRepository>(
        fileSystem, clock, ids, metrics, directory.path(),
        2ull * 1024ull * 1024ull * 1024ull, true, 1);
    repository->start();

    std::vector<User> users;
    for (unsigned int i = 0; i < 24; ++i) {
        const auto email = "reader" + std::to_string(i) + "@example.org";
        const auto created = repository->create({email, "Initial"});
        ASSERT_EQ(created.status, RepositoryStatus::Ok);
        users.push_back(*created.value);
    }

    std::atomic<bool> start{false};
    std::atomic<unsigned int> failures{0};
    auto waitForStart = [&] {
        while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
    };
    std::vector<std::thread> readers;
    for (unsigned int reader = 0; reader < 8; ++reader) {
        readers.emplace_back([&] {
            waitForStart();
            for (unsigned int round = 0; round < 50; ++round) {
                for (const auto& expected : users) {
                    const auto byId = repository->findById(expected.id);
                    const auto byEmail = repository->findByEmail(expected.email);
                    if (byId.status != RepositoryStatus::Ok || !byId.value ||
                        byId.value->id != expected.id || byEmail.status != RepositoryStatus::Ok ||
                        !byEmail.value || byEmail.value->id != expected.id)
                        ++failures;
                }
            }
        });
    }
    std::thread writer([&] {
        waitForStart();
        for (unsigned int round = 0; round < 6; ++round) {
            for (const auto& user : users) {
                const auto result = repository->update(
                    user.id, {user.email, "Revision " + std::to_string(round)});
                if (result.status != RepositoryStatus::Ok) ++failures;
            }
        }
    });

    start.store(true, std::memory_order_release);
    for (auto& reader : readers) reader.join();
    writer.join();
    EXPECT_EQ(failures.load(), 0u);
    for (const auto& user : users)
        EXPECT_EQ(repository->findById(user.id).status, RepositoryStatus::Ok);
}

TEST(UserRepositoryTest, PreventsASecondProcessWriterForTheSameDirectory) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto first =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    first->start();
    auto second =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    EXPECT_THROW(second->start(), std::system_error);
}

}  // namespace tecflix::users
