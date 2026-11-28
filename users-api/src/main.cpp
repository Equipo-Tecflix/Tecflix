#include "users/ApiServer.hpp"
#include "users/Config.hpp"
#include "users/NativeFileSystem.hpp"
#include "users/PrometheusMetrics.hpp"
#include "users/UserRepository.hpp"
#include "users/UserService.hpp"

#include <csignal>
#include <cstdlib>
#include <iostream>

namespace {

tecflix::users::ApiServer* activeServer = nullptr;

void stopServer(int) {
    if (activeServer != nullptr) activeServer->stop();
}

}  // namespace

int main() {
    using namespace tecflix::users;
    try {
        const auto config = Config::fromEnvironment();
        NativeFileSystem fileSystem;
        SystemClock clock;
        RandomIdGenerator idGenerator;
        PrometheusMetrics metrics;
        NullReplicator replicator;
        UserRepository repository(fileSystem, clock, idGenerator, metrics,
                                  config.dataDirectory, config.quotaBytes,
                                  config.syncWrites, config.pageCacheCapacity);

        // D12 keeps the listener closed until data validation and the fresh B-tree
        // rebuild are complete. Consequently /health is not network-reachable
        // during startup recovery; see the feature docs for this D12/D17 boundary.
        repository.start();
        UserService service(repository, replicator);
        ApiServer server(config, service, repository, metrics, [] {
            std::cerr << "Users API: fatal index error after data commit; terminating\n";
            std::_Exit(EXIT_FAILURE);
        });

        activeServer = &server;
        std::signal(SIGINT, stopServer);
        std::signal(SIGTERM, stopServer);
        std::cerr << "Users API: OpenTelemetry SDK/exporter is not configured. "
                     "/metrics currently exposes D21 Prometheus text only; this does "
                     "not satisfy the PDF OpenTelemetry requirement.\n";
        std::cout << "Tecflix Users API listening on :" << config.port
                  << " storage=" << config.dataDirectory.string() << '\n';
        const bool listening = server.listen();
        activeServer = nullptr;
        if (!listening) {
            std::cerr << "cannot bind Users API port " << config.port << '\n';
            return EXIT_FAILURE;
        }
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "Users API startup failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
