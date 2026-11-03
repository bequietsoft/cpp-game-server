#pragma once

// #include "common.h"

namespace app::routing {

enum class AccessType { PUBLIC, PRIVATE };
using HandlerFunc = std::function<Response(const Request&)>;

class Endpoint {
public:
    explicit Endpoint(
        std::string allowed_methods, AccessType access_type, HandlerFunc handler) 
        : allowed_methods_(std::move(allowed_methods))
        , access_type_(access_type), handler_(handler) {}

    const std::string& GetAllowedMethods() const { return allowed_methods_; }   
    std::string& GetAllowedMethods() { return allowed_methods_; }   

    const AccessType GetAccessType() const { return access_type_; }  
    AccessType GetAccessType() { return access_type_; }  

    Response MakeResponse(const Request& req) const { 
        return handler_(req); 
    }  

    bool IsAllowedMethod(boost::beast::http::verb verb) const {
        if (verb == boost::beast::http::verb::get &&
            allowed_methods_.find("GET") != std::string::npos) {
            return true;
        }

        if (verb == boost::beast::http::verb::head &&
            allowed_methods_.find("HEAD") != std::string::npos) {
            return true;
        }

        if (verb == boost::beast::http::verb::post &&
            allowed_methods_.find("POST") != std::string::npos) {
            return true;
        }

        return false;
    }

private:
    std::string allowed_methods_;
    AccessType access_type_;
    HandlerFunc handler_;
};

// Контейнер для хранения ручек
class Endpoints {
public:
    Endpoint& Add(beast::string_view target, Endpoint&& ep) {
        auto [it, inserted] = endpoints_.emplace(std::string(target), std::move(ep));
        return it->second;
    }

    Endpoint* Get(beast::string_view target) {
        std::string key(target);
        auto it = endpoints_.find(key);
        return it != endpoints_.end() ? &it->second : nullptr;
    }

    const Endpoint* Get(beast::string_view target) const {
        std::string key(target);
        auto it = endpoints_.find(key);
        return it != endpoints_.end() ? &it->second : nullptr;
    }

private:
    std::unordered_map<std::string, Endpoint> endpoints_;
};

} // namespace app::routing