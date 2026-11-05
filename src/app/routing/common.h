#pragma once

#include "../../http_server/http_server.h"

#include <boost/asio.hpp>
#include <boost/beast/http.hpp>
#include <boost/json.hpp>
#include <optional>

namespace app::routing {

namespace net = boost::asio;
namespace beast = boost::beast;
namespace http = http_server::beast::http;

using Response = http::response<http::string_body>;
using Request = http::request<http::string_body>;

Response MakeResponse(const Request& req, http::status status, 
    const beast::string_view content_type, const std::string& body, 
    std::optional<beast::string_view> allow = std::nullopt) {
    
        Response res(status, req.version());
    res.set(http::field::content_type, content_type);
    res.body() = body;
    res.set(http::field::content_length, std::to_string(body.size()));
    res.set(http::field::cache_control, "no-cache");
    res.keep_alive(req.keep_alive());
    
    if (allow.has_value()) {
        res.set(http::field::allow, allow.value());
    }
    
    if (req.method() == http::verb::head) {
        res.body().clear();
    } else {
        res.prepare_payload();
    }
    
    return res;
}

std::string MakeErrorBody(beast::string_view code, beast::string_view message) {
    boost::json::object err;
        err["code"]    = code;
        err["message"] = message;
    return boost::json::serialize(err);
}

}  // namespace app::routing