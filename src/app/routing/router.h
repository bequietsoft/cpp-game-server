#pragma once

#include "common.h"
#include "api_handler.h"
#include "static_handler.h"
// #include "../logger.h"

namespace app::routing {

template <typename ApiHandlerType, typename StaticHandlerType>
class Router {
public:
    Router(ApiHandlerType& api_handler, StaticHandlerType& static_handler)
        : api_handler_{api_handler}
        , static_handler_{static_handler} {}

    Router(const Router&) = delete;
    Router& operator=(const Router&) = delete;

    Router(Router&&) = default;
    Router& operator=(Router&&) = default;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req, Send&& send) {
        auto target = req.target();
        if (target.starts_with("/api/")) {
            api_handler_(std::move(req), std::forward<Send>(send));
        } else {
            static_handler_(std::move(req), std::forward<Send>(send));
        }
    }

private:
    ApiHandlerType& api_handler_;
    StaticHandlerType& static_handler_;
};

}  // namespace app::routing
