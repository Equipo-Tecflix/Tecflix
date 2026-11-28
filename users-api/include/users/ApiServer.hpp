#pragma once

#include "users/Config.hpp"
#include "users/PrometheusMetrics.hpp"
#include "users/UserRepository.hpp"
#include "users/UserService.hpp"

#include <functional>
#include <memory>
#include <string>

namespace httplib {
class Server;
}

namespace tecflix::users {

class ApiServer {
public:
    ApiServer(const Config& config, UserService& service, UserRepository& repository,
              IMetrics& metrics, std::function<void()> fatalHandler);
    ~ApiServer();

    bool listen();
    int bindAnyPort(const std::string& host);
    void serve();
    void stop();

private:
    void registerRoutes();
    static std::string routeLabel(const std::string& method, const std::string& path);

    const Config& config_;
    UserService& service_;
    UserRepository& repository_;
    IMetrics& metrics_;
    std::function<void()> fatalHandler_;
    std::unique_ptr<httplib::Server> server_;
};

}  // namespace tecflix::users
