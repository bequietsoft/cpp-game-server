#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <utility>

#include <boost/json.hpp>
#include <boost/log/trivial.hpp>

#include "../boost_log.h"
#include "routing/router.h"

namespace app {

namespace beast = boost::beast;
namespace http = beast::http;
namespace json = boost::json;

template <typename ApiHandlerType, typename StaticHandlerType>
class LoggingRouter {
public:
    explicit LoggingRouter(routing::Router<ApiHandlerType, StaticHandlerType>&& router)
        : router_{std::move(router)} {}

    LoggingRouter(const LoggingRouter&) = delete;
    LoggingRouter& operator=(const LoggingRouter&) = delete;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req,
                    Send&& send,
                    std::string_view remote_address) {
        
        constexpr bool DBG_LOG_OFF = false; // DBG LOG OFF

        auto ip = std::string(remote_address);
        auto uri = std::string(req.target());
        auto method = std::string(req.method_string());

        // Логируем получение запроса
        json::value request_data{
            {"ip", ip},
            {"URI", uri},
            {"method", method}
        };

        if (!DBG_LOG_OFF) {
            BOOST_LOG_TRIVIAL(info) << boost::log::add_value(additional_data, request_data)
                                    << "request received"sv;
        }

        // Засекаем время
        auto start = std::chrono::steady_clock::now();

        // Оборачиваем send, чтобы залогировать ответ
        auto send_wrapper =
            [start, ip, send = std::forward<Send>(send)](auto&& response) mutable {
                auto end = std::chrono::steady_clock::now();
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
                auto us = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

                // Извлекаем content_type
                json::value content_type_val;
                auto ct = response[http::field::content_type];
                if (!ct.empty()) {
                    content_type_val = std::string(ct);
                } else {
                    content_type_val = "";//nullptr;
                }

                json::value response_data{
                    {"ip", ip},
                    {"response_time", static_cast<int64_t>(ms)},
                    {"response_time (us)", static_cast<int64_t>(us)},
                    {"code", response.result_int()},
                    {"content_type", content_type_val}
                };

                if (!DBG_LOG_OFF) {
                    BOOST_LOG_TRIVIAL(info) << boost::log::add_value(additional_data, response_data)
                                            << "response sent"sv;
                }

                send(std::forward<decltype(response)>(response));
            };

        router_(std::forward<decltype(req)>(req), std::move(send_wrapper));
    }

private:
    routing::Router<ApiHandlerType, StaticHandlerType> router_;
};

}  // namespace app
