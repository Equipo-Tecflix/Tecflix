#include "test_support.hpp"

#include "users/ApiServer.hpp"
#include "users/UserService.hpp"

#include "httplib.h"
#include "json.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace tecflix::users {
namespace {

class ServerThread {
public:
    explicit ServerThread(ApiServer& server) : server_(server), thread_([&] { server_.serve(); }) {}
    ~ServerThread() {
        server_.stop();
        if (thread_.joinable()) thread_.join();
    }

private:
    ApiServer& server_;
    std::thread thread_;
};

httplib::Client makeClient(int port) {
    httplib::Client client("127.0.0.1", port);
    client.set_connection_timeout(1, 0);
    client.set_read_timeout(2, 0);
    return client;
}

std::string errorCode(const std::string& body) {
    return nlohmann::json::parse(body).at("error").at("code").get<std::string>();
}

}  // namespace

TEST(UsersApiTest, ExercisesRegistrationLookupUpdateDeleteAndErrors) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    NullReplicator replicator;
    UserService service(*repository, replicator);
    Config config;
    config.corsOrigin = "http://localhost:5173";
    ApiServer server(config, service, *repository, metrics, [] {});
    const int port = server.bindAnyPort("127.0.0.1");
    ASSERT_GT(port, 0);
    ServerThread serving(server);
    auto client = makeClient(port);

    auto health = client.Get("/health");
    for (unsigned int attempt = 0; attempt < 50 && !health; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        health = client.Get("/health");
    }
    ASSERT_TRUE(health);
    EXPECT_EQ(health->status, 200);

    auto methodNotAllowed = client.Patch("/health");
    ASSERT_TRUE(methodNotAllowed);
    EXPECT_EQ(methodNotAllowed->status, 405);
    const auto methodNotAllowedBody = nlohmann::json::parse(methodNotAllowed->body);
    EXPECT_EQ(methodNotAllowedBody.at("error").at("code"), "method_not_allowed");
    EXPECT_TRUE(methodNotAllowedBody.at("error").at("message").is_string());

    auto created = client.Post("/users", R"({"email":"Alice@Example.org","nombre":" Alice "})",
                              "application/json");
    ASSERT_TRUE(created);
    ASSERT_EQ(created->status, 201);
    EXPECT_EQ(created->get_header_value("Access-Control-Allow-Origin"),
              "http://localhost:5173");
    EXPECT_NE(created->get_header_value("Location").find("/users/u_"), std::string::npos);
    const auto user = nlohmann::json::parse(created->body);
    const auto id = user.at("id").get<std::string>();
    EXPECT_EQ(user.at("email"), "alice@example.org");
    EXPECT_EQ(user.at("version"), 1);

    auto byEmail = client.Get("/users?email=ALICE%40example.org");
    ASSERT_TRUE(byEmail);
    EXPECT_EQ(byEmail->status, 200);
    auto byId = client.Get("/users/" + id);
    ASSERT_TRUE(byId);
    EXPECT_EQ(byId->status, 200);

    auto duplicate = client.Post("/users", R"({"email":"alice@example.org","nombre":"Other"})",
                                 "application/json");
    ASSERT_TRUE(duplicate);
    EXPECT_EQ(duplicate->status, 409);
    EXPECT_EQ(nlohmann::json::parse(duplicate->body).at("error").at("code"), "email_taken");

    const auto putPath = "/users/" + id;
    auto updated = client.Put(putPath, R"({"email":"alice@example.org","nombre":"Alicia"})",
                              "application/json");
    ASSERT_TRUE(updated);
    EXPECT_EQ(updated->status, 200);
    EXPECT_EQ(nlohmann::json::parse(updated->body).at("version"), 2);
    auto repeated = client.Put(putPath, R"({"email":"alice@example.org","nombre":"Alicia"})",
                               "application/json");
    ASSERT_TRUE(repeated);
    EXPECT_EQ(nlohmann::json::parse(repeated->body).at("version"), 2);

    auto invalidJson = client.Post("/users", "{", "application/json");
    ASSERT_TRUE(invalidJson);
    EXPECT_EQ(invalidJson->status, 400);
    EXPECT_EQ(nlohmann::json::parse(invalidJson->body).at("error").at("code"),
              "invalid_json");
    auto unknown = client.Post("/users", R"({"email":"x@y","nombre":"X","id":"bad"})",
                               "application/json");
    ASSERT_TRUE(unknown);
    EXPECT_EQ(unknown->status, 400);
    EXPECT_EQ(nlohmann::json::parse(unknown->body).at("error").at("code"),
              "unknown_field");
    auto unsupportedType = client.Post("/users", R"({"email":"x@y","nombre":"X"})",
                                      "text/plain");
    ASSERT_TRUE(unsupportedType);
    EXPECT_EQ(unsupportedType->status, 415);
    auto oversized = client.Post("/users", std::string(9 * 1024, 'x'), "application/json");
    ASSERT_TRUE(oversized);
    EXPECT_EQ(oversized->status, 413);
    auto invalidId = client.Get("/users/not-an-id");
    ASSERT_TRUE(invalidId);
    EXPECT_EQ(invalidId->status, 400);
    EXPECT_EQ(nlohmann::json::parse(invalidId->body).at("error").at("code"),
              "invalid_id");

    auto deleted = client.Delete(putPath);
    ASSERT_TRUE(deleted);
    EXPECT_EQ(deleted->status, 204);
    auto absent = client.Get(putPath);
    ASSERT_TRUE(absent);
    EXPECT_EQ(absent->status, 404);
    EXPECT_EQ(nlohmann::json::parse(absent->body).at("error").at("code"), "not_found");
    auto scrape = client.Get("/metrics");
    ASSERT_TRUE(scrape);
    EXPECT_EQ(scrape->status, 200);
    EXPECT_NE(scrape->body.find("tecflix_http_requests_total"), std::string::npos);
}

TEST(UsersApiTest, RejectedMethodWithBodyDoesNotDesynchronizeConnection) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    NullReplicator replicator;
    UserService service(*repository, replicator);
    Config config;
    ApiServer server(config, service, *repository, metrics, [] {});
    const int port = server.bindAnyPort("127.0.0.1");
    ASSERT_GT(port, 0);
    ServerThread serving(server);
    auto client = makeClient(port);
    client.set_keep_alive(true);

    auto health = client.Get("/health");
    for (unsigned int attempt = 0; attempt < 50 && !health; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        health = client.Get("/health");
    }
    ASSERT_TRUE(health);

    // Rejecting a method before the router reads the body must not leave the
    // body bytes queued on a keep-alive connection. The 405 closes the
    // connection, so the next request is served on a fresh socket instead of
    // being parsed as part of the leftover body. The body is larger than the
    // server receive buffer so the leftover bytes cannot be discarded with it.
    const std::string largeBody = R"({"email":")" + std::string(6000, 'a') + R"("})";
    auto rejected = client.Patch("/health", largeBody, "application/json");
    ASSERT_TRUE(rejected);
    EXPECT_EQ(rejected->status, 405);
    EXPECT_EQ(nlohmann::json::parse(rejected->body).at("error").at("code"),
              "method_not_allowed");
    EXPECT_EQ(rejected->get_header_value("Connection"), "close");
    EXPECT_EQ(rejected->get_header_value("Keep-Alive"), "");

    auto next = client.Get("/health");
    ASSERT_TRUE(next);
    EXPECT_EQ(next->status, 200);
}

TEST(UsersApiTest, CoversRemainingContractRoutesAndErrorCodes) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    repository->start();
    NullReplicator replicator;
    UserService service(*repository, replicator);
    Config config;
    config.corsOrigin = "http://localhost:5173";
    ApiServer server(config, service, *repository, metrics, [] {});
    const int port = server.bindAnyPort("127.0.0.1");
    ASSERT_GT(port, 0);
    ServerThread serving(server);
    auto client = makeClient(port);

    auto health = client.Get("/health");
    for (unsigned int attempt = 0; attempt < 50 && !health; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        health = client.Get("/health");
    }
    ASSERT_TRUE(health);
    ASSERT_EQ(health->status, 200);

    auto missingEmail = client.Get("/users");
    ASSERT_TRUE(missingEmail);
    EXPECT_EQ(missingEmail->status, 400);
    EXPECT_EQ(errorCode(missingEmail->body), "invalid_field");

    auto invalidEmail = client.Get("/users?email=not-an-email");
    ASSERT_TRUE(invalidEmail);
    EXPECT_EQ(invalidEmail->status, 400);
    EXPECT_EQ(errorCode(invalidEmail->body), "invalid_field");

    const std::string absentId = "/users/u_00000000000000000000000000000000";
    auto absentGet = client.Get(absentId);
    ASSERT_TRUE(absentGet);
    EXPECT_EQ(absentGet->status, 404);
    EXPECT_EQ(errorCode(absentGet->body), "not_found");

    auto absentPut =
        client.Put(absentId, R"({"email":"ghost@example.org","nombre":"Ghost"})",
                   "application/json");
    ASSERT_TRUE(absentPut);
    EXPECT_EQ(absentPut->status, 404);
    EXPECT_EQ(errorCode(absentPut->body), "not_found");

    auto absentDelete = client.Delete(absentId);
    ASSERT_TRUE(absentDelete);
    EXPECT_EQ(absentDelete->status, 404);
    EXPECT_EQ(errorCode(absentDelete->body), "not_found");

    auto unknownRoute = client.Get("/does-not-exist");
    ASSERT_TRUE(unknownRoute);
    EXPECT_EQ(unknownRoute->status, 404);
    EXPECT_EQ(errorCode(unknownRoute->body), "not_found");

    auto missingField =
        client.Post("/users", R"({"email":"missing@example.org"})", "application/json");
    ASSERT_TRUE(missingField);
    EXPECT_EQ(missingField->status, 400);
    EXPECT_EQ(errorCode(missingField->body), "invalid_field");

    auto quotaField =
        client.Post("/users", R"({"email":"quota@example.org","nombre":"Quota","cuota_bytes":1})",
                    "application/json");
    ASSERT_TRUE(quotaField);
    EXPECT_EQ(quotaField->status, 400);
    EXPECT_EQ(errorCode(quotaField->body), "unknown_field");

    auto preflight = client.Options("/users");
    ASSERT_TRUE(preflight);
    EXPECT_EQ(preflight->status, 204);
    EXPECT_EQ(preflight->get_header_value("Access-Control-Allow-Origin"),
              "http://localhost:5173");
    EXPECT_NE(preflight->get_header_value("Access-Control-Allow-Methods").find("POST"),
              std::string::npos);
    EXPECT_NE(preflight->get_header_value("Access-Control-Allow-Headers").find("Content-Type"),
              std::string::npos);

    auto first = client.Post("/users", R"({"email":"one@example.org","nombre":"One"})",
                             "application/json");
    ASSERT_TRUE(first);
    ASSERT_EQ(first->status, 201);
    auto second = client.Post("/users", R"({"email":"two@example.org","nombre":"Two"})",
                              "application/json");
    ASSERT_TRUE(second);
    ASSERT_EQ(second->status, 201);
    const auto secondId = nlohmann::json::parse(second->body).at("id").get<std::string>();

    auto conflict = client.Put("/users/" + secondId,
                               R"({"email":"one@example.org","nombre":"Two"})",
                               "application/json");
    ASSERT_TRUE(conflict);
    EXPECT_EQ(conflict->status, 409);
    EXPECT_EQ(errorCode(conflict->body), "email_taken");
}

TEST(UsersApiTest, ReportsUnavailableWhileTheRepositoryIsNotReady) {
    test::TempDirectory directory;
    NativeFileSystem fileSystem;
    test::FixedClock clock;
    test::SequenceIdGenerator ids;
    PrometheusMetrics metrics;
    auto repository =
        test::makeRepository(fileSystem, clock, ids, metrics, directory.path());
    // The repository is deliberately not started: the listener exists but the
    // storage is not ready, which is the only observable /health 503 case once
    // D12 has opened the port.
    NullReplicator replicator;
    UserService service(*repository, replicator);
    Config config;
    ApiServer server(config, service, *repository, metrics, [] {});
    const int port = server.bindAnyPort("127.0.0.1");
    ASSERT_GT(port, 0);
    ServerThread serving(server);
    auto client = makeClient(port);

    auto health = client.Get("/health");
    for (unsigned int attempt = 0; attempt < 50 && !health; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        health = client.Get("/health");
    }
    ASSERT_TRUE(health);
    EXPECT_EQ(health->status, 503);
    EXPECT_EQ(nlohmann::json::parse(health->body).at("status"), "unavailable");
}

}  // namespace tecflix::users
