#include "users/ApiServer.hpp"

#include "httplib.h"
#include "json.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <regex>
#include <stdexcept>

namespace tecflix::users {
namespace {

using Json = nlohmann::json;
using SteadyClock = std::chrono::steady_clock;
thread_local SteadyClock::time_point requestStarted;

void sendJson(httplib::Response& response, int status, const Json& body) {
    response.status = status;
    response.set_content(body.dump(), "application/json; charset=utf-8");
}

void sendError(httplib::Response& response, int status, const std::string& code,
               const std::string& message) {
    sendJson(response, status, {{"error", {{"code", code}, {"message", message}}}});
}

std::string iso8601(std::int64_t seconds) {
    const std::time_t value = static_cast<std::time_t>(seconds);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &value) != 0) throw std::runtime_error("timestamp_out_of_range");
#else
    if (gmtime_r(&value, &utc) == nullptr) throw std::runtime_error("timestamp_out_of_range");
#endif
    char buffer[32]{};
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc) == 0)
        throw std::runtime_error("timestamp_out_of_range");
    return buffer;
}

Json userJson(const User& user) {
    return {{"id", user.id.toString()},
            {"email", user.email},
            {"nombre", user.nombre},
            {"cuota_bytes", user.cuotaBytes},
            {"fecha_registro", iso8601(user.fechaRegistro)},
            {"actualizado_en", iso8601(user.actualizadoEn)},
            {"version", user.version}};
}

bool isJsonContentType(const httplib::Request& request) {
    if (!request.has_header("Content-Type")) return false;
    auto type = request.get_header_value("Content-Type");
    const auto semicolon = type.find(';');
    if (semicolon != std::string::npos) type.resize(semicolon);
    while (!type.empty() && type.back() == ' ') type.pop_back();
    while (!type.empty() && type.front() == ' ') type.erase(type.begin());
    for (auto& ch : type) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    }
    return type == "application/json";
}

bool isKnownRoute(const std::string& path) {
    static const std::regex userId("^/users/[^/]+$");
    return path == "/health" || path == "/metrics" || path == "/users" ||
           std::regex_match(path, userId);
}

bool isMethodAllowedForRoute(const std::string& method, const std::string& path) {
    // cpp-httplib dispatches HEAD through the GET handlers and Users API
    // registers OPTIONS as a wildcard preflight route.
    if (method == "OPTIONS") return true;
    if (path == "/health" || path == "/metrics")
        return method == "GET" || method == "HEAD";
    if (path == "/users") return method == "GET" || method == "HEAD" || method == "POST";
    if (path.rfind("/users/", 0) == 0 && isKnownRoute(path))
        return method == "GET" || method == "HEAD" || method == "PUT" ||
               method == "DELETE";
    return true;
}

bool parseUserBody(const httplib::Request& request, UserInput& input,
                   httplib::Response& response) {
    if (!isJsonContentType(request)) {
        sendError(response, 415, "unsupported_media_type", "Content-Type must be application/json");
        return false;
    }
    Json body;
    try {
        body = Json::parse(request.body);
    } catch (...) {
        sendError(response, 400, "invalid_json", "Request body is not valid JSON");
        return false;
    }
    if (!body.is_object()) {
        sendError(response, 400, "invalid_json", "Request body must be a JSON object");
        return false;
    }
    for (auto it = body.begin(); it != body.end(); ++it) {
        if (it.key() != "email" && it.key() != "nombre") {
            sendError(response, 400, "unknown_field", "Request contains an unknown field");
            return false;
        }
    }
    if (!body.contains("email") || !body["email"].is_string() ||
        !body.contains("nombre") || !body["nombre"].is_string()) {
        sendError(response, 400, "invalid_field", "email and nombre must be strings");
        return false;
    }
    input.email = body["email"].get<std::string>();
    input.nombre = body["nombre"].get<std::string>();
    return true;
}

void sendServiceError(httplib::Response& response, ServiceStatus status) {
    switch (status) {
        case ServiceStatus::InvalidEmail:
        case ServiceStatus::InvalidName:
            sendError(response, 400, "invalid_field", "A user field is invalid");
            return;
        case ServiceStatus::NotFound:
            sendError(response, 404, "not_found", "User was not found");
            return;
        case ServiceStatus::DuplicateEmail:
            sendError(response, 409, "email_taken", "Email is already in use");
            return;
        case ServiceStatus::Unavailable:
            sendError(response, 503, "storage_unavailable", "User storage is unavailable");
            return;
        case ServiceStatus::InternalError:
            sendError(response, 500, "internal_error", "An internal error occurred");
            return;
        case ServiceStatus::Ok:
            return;
    }
}

}  // namespace

ApiServer::ApiServer(const Config& config, UserService& service,
                     UserRepository& repository, IMetrics& metrics,
                     std::function<void()> fatalHandler)
    : config_(config), service_(service), repository_(repository), metrics_(metrics),
      fatalHandler_(std::move(fatalHandler)), server_(std::make_unique<httplib::Server>()) {
    registerRoutes();
}

ApiServer::~ApiServer() { stop(); }

bool ApiServer::listen() { return server_->listen("0.0.0.0", config_.port); }

int ApiServer::bindAnyPort(const std::string& host) { return server_->bind_to_any_port(host); }

void ApiServer::serve() { server_->listen_after_bind(); }

void ApiServer::stop() { server_->stop(); }

std::string ApiServer::routeLabel(const std::string& method, const std::string& path) {
    static const std::regex userId("^/users/[^/]+$");
    if (path == "/health" || path == "/metrics" || path == "/users") return path;
    if (std::regex_match(path, userId)) return "/users/{id}";
    return method == "OPTIONS" ? "cors-preflight" : "other";
}

void ApiServer::registerRoutes() {
    server_->set_payload_max_length(8 * 1024);
    server_->set_keep_alive_max_count(1000);
    server_->set_pre_routing_handler([](const httplib::Request& request,
                                        httplib::Response& response) {
        requestStarted = SteadyClock::now();
        if (isKnownRoute(request.path) &&
            !isMethodAllowedForRoute(request.method, request.path)) {
            sendError(response, 405, "method_not_allowed", "HTTP method is not supported");
            // The pre-routing rejection happens before cpp-httplib reads the
            // request body, so any unread bytes would be parsed as the next
            // request on a reused keep-alive connection. Close it instead.
            response.set_header("Connection", "close");
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    server_->set_post_routing_handler([this](const httplib::Request&, httplib::Response& response) {
        if (response.get_header_value("Connection") == "close")
            response.headers.erase("Keep-Alive");
        response.set_header("Access-Control-Allow-Origin", config_.corsOrigin);
    });
    server_->set_logger([this](const httplib::Request& request,
                               const httplib::Response& response) {
        const auto elapsed = std::chrono::duration<double>(SteadyClock::now() - requestStarted)
                                 .count();
        const auto route = routeLabel(request.method, request.path);
        metrics_.increment("tecflix_http_requests_total",
                           {{"route", route},
                            {"method", request.method},
                            {"status", std::to_string(response.status)}});
        metrics_.observe("tecflix_http_request_duration_seconds", elapsed,
                         {{"route", route}});
    });
    server_->set_error_handler([](const httplib::Request&, httplib::Response& response) {
        if (response.status == 413)
            sendError(response, 413, "payload_too_large", "Request body exceeds 8 KiB");
        else if (response.status == 404)
            sendError(response, 404, "not_found", "Route or user was not found");
        else if (response.status == 405)
            sendError(response, 405, "method_not_allowed", "HTTP method is not supported");
    });
    server_->set_exception_handler(
        [this](const httplib::Request&, httplib::Response& response, std::exception_ptr) {
            metrics_.increment("tecflix_http_exceptions_total");
            sendError(response, 500, "internal_error", "An internal error occurred");
            if (repository_.fatal() && fatalHandler_) fatalHandler_();
        });

    server_->Options(".*", [this](const httplib::Request&, httplib::Response& response) {
        response.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
        response.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
        response.status = 204;
    });

    server_->Get("/health", [this](const httplib::Request&, httplib::Response& response) {
        if (!repository_.ready()) {
            sendJson(response, 503, {{"status", "unavailable"}});
            return;
        }
        sendJson(response, 200, {{"status", "ok"}});
    });

    server_->Get("/metrics", [this](const httplib::Request&, httplib::Response& response) {
        response.set_content(metrics_.renderPrometheus(),
                             "text/plain; version=0.0.4; charset=utf-8");
    });

    server_->Post("/users", [this](const httplib::Request& request,
                                   httplib::Response& response) {
        UserInput input;
        if (!parseUserBody(request, input, response)) return;
        const auto result = service_.create(input);
        if (result.status != ServiceStatus::Ok) {
            sendServiceError(response, result.status);
            return;
        }
        response.set_header("Location", "/users/" + result.value->id.toString());
        sendJson(response, 201, userJson(*result.value));
    });

    server_->Get("/users", [this](const httplib::Request& request,
                                  httplib::Response& response) {
        if (!request.has_param("email")) {
            sendError(response, 400, "invalid_field", "email query parameter is required");
            return;
        }
        const auto result = service_.getByEmail(request.get_param_value("email"));
        if (result.status != ServiceStatus::Ok) {
            sendServiceError(response, result.status);
            return;
        }
        sendJson(response, 200, userJson(*result.value));
    });

    server_->Get(R"(/users/([^/]+))", [this](const httplib::Request& request,
                                             httplib::Response& response) {
        UserId id;
        if (!UserId::parse(request.matches[1], id)) {
            sendError(response, 400, "invalid_id", "User id has an invalid format");
            return;
        }
        const auto result = service_.getById(id);
        if (result.status != ServiceStatus::Ok) {
            sendServiceError(response, result.status);
            return;
        }
        sendJson(response, 200, userJson(*result.value));
    });

    server_->Put(R"(/users/([^/]+))", [this](const httplib::Request& request,
                                             httplib::Response& response) {
        UserId id;
        if (!UserId::parse(request.matches[1], id)) {
            sendError(response, 400, "invalid_id", "User id has an invalid format");
            return;
        }
        UserInput input;
        if (!parseUserBody(request, input, response)) return;
        const auto result = service_.update(id, input);
        if (result.status != ServiceStatus::Ok) {
            sendServiceError(response, result.status);
            return;
        }
        sendJson(response, 200, userJson(*result.value));
    });

    server_->Delete(R"(/users/([^/]+))", [this](const httplib::Request& request,
                                                 httplib::Response& response) {
        UserId id;
        if (!UserId::parse(request.matches[1], id)) {
            sendError(response, 400, "invalid_id", "User id has an invalid format");
            return;
        }
        const auto status = service_.erase(id);
        if (status != ServiceStatus::Ok) {
            sendServiceError(response, status);
            return;
        }
        response.status = 204;
    });
}

}  // namespace tecflix::users
