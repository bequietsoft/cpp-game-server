#pragma once

#include "endpoints.h"
#include "../application.h"

#include <string_view>
#include <iostream>//dbg

constexpr boost::string_view BEARER = "Bearer ";
constexpr size_t BEARER_SIZE = BEARER.size();

namespace json = boost::json;

namespace app::routing {

class ApiHandler {
public:
    explicit ApiHandler(app::Application& application, 
        net::strand<net::io_context::executor_type>& strand, bool debug_mode = false) 
        : application_{application}, strand_{strand}, debug_mode_(debug_mode) {

        endpoints_.Add("/api/v1/maps", Endpoint("GET, HEAD", AccessType::PUBLIC,
            [this](const Request& req) { return GetMaps_(req); } ));

        endpoints_.Add("/api/v1/game/records", Endpoint("GET, HEAD", AccessType::PUBLIC,
            [this](const Request& req) { return GetRecords_(req, 0, 100); } ));

        endpoints_.Add("/api/v1/game/join", Endpoint("POST", AccessType::PUBLIC,
            [this](const Request& req) { return PostJoinGame_(req); } ));

        endpoints_.Add("/api/v1/game/players", Endpoint("GET, HEAD", AccessType::PRIVATE,
            [this](const Request& req) { return GetPlayers_(req); } ));
        
        endpoints_.Add("/api/v1/game/state", Endpoint("GET, HEAD", AccessType::PRIVATE,
            [this](const Request& req) { return GetGameState_(req); } ));

        endpoints_.Add("/api/v1/game/player/action", Endpoint("POST", AccessType::PRIVATE,
            [this](const Request& req) { return PostGameAction_(req); } ));
                
        // Режим отладки
        if (debug_mode) {
            endpoints_.Add("/api/v1/game/tick", Endpoint("POST", AccessType::PUBLIC,
                [this](const Request& req) { return PostGameTick_(req); } ));

            endpoints_.Add("/api/v1/game/sessions/status", Endpoint("GET", AccessType::PUBLIC,
                [this](const Request& req) { return GetSessionsStatus_(req); } ));
            
                endpoints_.Add("/api/v1/game/maps/status", Endpoint("GET", AccessType::PUBLIC,
                [this](const Request& req) { return GetMapsStatus_(req); } ));
        }
    }

    ApiHandler(const ApiHandler&) = delete;
    ApiHandler& operator=(const ApiHandler&) = delete;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req, Send&& send) {
        net::post(strand_,
            [this, req = std::move(req), send = std::forward<Send>(send)]() mutable {
                send(std::move(HandleRequest_(std::move(req))));
            });
    }

private:
    app::Application& application_;
    net::strand<net::io_context::executor_type>& strand_;
    bool debug_mode_;

    Endpoints endpoints_;
    
    std::string RetriveToken(const Request& req) const;

    const app::Session* ValidateSession_(
        const Request& req, std::optional<Response>& auth_error) const;

    std::optional<json::value> ValidateObject_(
    const Request& req, std::optional<Response>& json_error) const;

    std::optional<std::pair<size_t, size_t>> ParseRecordsParams_(
        const Request& req, std::optional<Response>& json_error) const;

    Response HandleRequest_(
        http::request<http::string_body>&& req) const;
    
    Response GetMaps_(const Request& req) const;
    Response GetRecords_(const Request& req, int offset, int limit) const;
    Response GetMapById_(const Request& req, std::string_view id) const;
    Response GetPlayers_(const Request& req) const;

    Response PostJoinGame_(const Request& req);
    Response GetGameState_(const Request& req) const;

    Response PostGameAction_(const Request& req);
    Response PostGameTick_(const Request& req);

    Response GetSessionsStatus_(const Request& req) const;
    Response GetMapsStatus_(const Request& req) const;
};

std::string ApiHandler::RetriveToken(const Request& req) const  {
    boost::optional<beast::string_view> auth = req[http::field::authorization];
    auto token_sv = auth->substr(BEARER_SIZE);
    return std::move(std::string(token_sv));
}

// Возвращает nullptr, если токен невалиден или игрок не найден.
// Если токен валиден, но игрока нет - тоже nullptr.
// Ошибки отдаются через optional<Response>.
const app::Session* ApiHandler::ValidateSession_(const Request& req, std::optional<Response>& auth_error) const {

    boost::optional<beast::string_view> auth = req[http::field::authorization];
    if (!auth) {
        auth_error = MakeResponse(req, http::status::unauthorized,
            "application/json", MakeErrorBody("invalidToken", "Authorization header is missing"));
        return nullptr;
    }

    // Проверка формата "Bearer <token>"
    if (auth->size() <= BEARER_SIZE) {
        auth_error = MakeResponse(req, http::status::unauthorized,
            "application/json", MakeErrorBody("invalidToken", "Invalid authorization header format"));
        return nullptr;
    }

    // Проверка префикса
    if (auth->substr(0, BEARER_SIZE) != BEARER) {
        auth_error = MakeResponse(req, http::status::unauthorized,
            "application/json", MakeErrorBody("invalidToken", "Invalid authorization header format"));
        return nullptr;
    }

    // Извлекаем токен как string_view (без аллокаций)
    auto token_sv = auth->substr(BEARER_SIZE);

    // Валидация формата токена: ровно 32 hex-символа
    if (token_sv.size() != 32) {
        auth_error = MakeResponse(req, http::status::unauthorized,
            "application/json", MakeErrorBody("invalidToken", "Invalid token length"));
        return nullptr;
    }

    for (char c : token_sv) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            auth_error = MakeResponse(req, http::status::unauthorized,
                "application/json", MakeErrorBody("invalidToken", "Invalid token characters"));
            return nullptr;
        }
    }
    
    std::string token(token_sv);
    const app::Session* session = application_.GetSessionByToken(token);
    if (!session) {
        auth_error = MakeResponse(req, http::status::unauthorized,
            "application/json", MakeErrorBody("unknownToken", "Player token has not been found"));
        return nullptr;
    }

    return session;
}

std::optional<json::value> ApiHandler::ValidateObject_(
    const Request& req, std::optional<Response>& json_error) const {
    
    boost::optional<beast::string_view> ct = req[http::field::content_type];
    if (!ct || ct->compare("application/json") != 0) {
        json_error = MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Content-Type must be application/json"));
        return std::nullopt;
    }

    boost::json::error_code ec;
    auto doc = boost::json::parse(req.body(), ec);
    if (ec) {
        json_error = MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "JSON parse error"));
        return std::nullopt;
    }

    if (!doc.is_object()) {
        json_error = MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Invalid JSON structure"));
        return std::nullopt;
    }

    return doc;  // возвращаем по значению — данные живут
}

// Парсинг query-параметров
std::optional<std::pair<size_t, size_t>> ApiHandler::ParseRecordsParams_(
    const Request& req, std::optional<Response>& json_error) const {
    // значения по умолчанию
    size_t start = 0;
    size_t max_items = 100;

    auto make_invalid = [&req, &json_error](std::string_view msg) {
        json_error = MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", std::string(msg)));
    };

    // Вырезаем строку из target: "/api/v1/game/records?start=10&maxItems=5"
    boost::string_view target = req.target();
    const size_t query_pos = target.find('?');
    if (query_pos == boost::string_view::npos) {
        return std::make_pair(start, max_items); // оба параметра опциональны
    }

    const boost::string_view query = target.substr(query_pos + 1);

    // Разбираем пары key=value
    size_t pos = 0;
    while (pos < query.size()) {
        const size_t amp_pos = query.find('&', pos);
        const boost::string_view pair = query.substr(
            pos, amp_pos == boost::string_view::npos ? boost::string_view::npos : amp_pos - pos);
        pos = amp_pos == boost::string_view::npos ? query.size() : amp_pos + 1;

        if (pair.empty()) continue;

        const size_t eq_pos = pair.find('=');
        if (eq_pos == boost::string_view::npos) {
            make_invalid("Malformed query parameter");
            return std::nullopt;
        }

        const boost::string_view key = pair.substr(0, eq_pos);
        const boost::string_view value = pair.substr(eq_pos + 1);

        // Парсим неотрицательное число
        auto parse_number = [](boost::string_view sv, size_t& out) {
            size_t result = 0;
            if (sv.empty()) return false;
            for (char c : sv) {
                if (c < '0' || c > '9') return false;
                const size_t digit = static_cast<size_t>(c - '0');
                if (result > (std::numeric_limits<size_t>::max() - digit) / 10)
                    return false; // защита от переполнения
                result = result * 10 + digit;
            }
            out = result;
            return true;
        };

        if (key == "start") {
            if (!parse_number(value, start)) {
                make_invalid("Invalid 'start' parameter");
                return std::nullopt;
            }
        } else if (key == "maxItems") {
            if (!parse_number(value, max_items)) {
                make_invalid("Invalid 'maxItems' parameter");
                return std::nullopt;
            }
        }
        // Незнакомые параметры игнорируем
    }

    if (max_items > 100) {
        make_invalid("maxItems cannot exceed 100");
        return std::nullopt;
    }

    return std::make_pair(start, max_items);
}

// Обработка запроса
Response ApiHandler::HandleRequest_(http::request<http::string_body>&& req) const {
    auto target = req.target();
    
    const std::string api_version_prefix = "/api/v1/";
    if (target.size() < api_version_prefix.size() ||
        target.substr(0, api_version_prefix.size()) != api_version_prefix) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("badRequest", "Unsupported API version"));
    }

    // Точное совпадение
    if (const Endpoint* ep_ptr = endpoints_.Get(target)) {
        if (!ep_ptr->IsAllowedMethod(req.method())) { 
            return MakeResponse(req, http::status::method_not_allowed,
                "application/json", MakeErrorBody("invalidMethod", 
                "Only '" + ep_ptr->GetAllowedMethods() +  "' method is expected"),
                ep_ptr->GetAllowedMethods());
        }

        if (ep_ptr->GetAccessType() == AccessType::PRIVATE) {
            std::optional<Response> auth_error;
            ValidateSession_(req, auth_error);
            if (auth_error) return *auth_error;
        }

        return ep_ptr->MakeResponse(req);
    }

    // Динамический маршрут: /api/v1/maps/<id>
    const std::string maps_prefix = "/api/v1/maps/";
    if (target.size() > maps_prefix.size() &&
        target.substr(0, maps_prefix.size()) == maps_prefix) {
        
        if (req.method() != http::verb::get && req.method() != http::verb::head) {
            return MakeResponse(req, http::status::method_not_allowed,
                "application/json", MakeErrorBody("invalidMethod", 
                "Only 'GET, HEAD' method is expected"), "GET, HEAD");
        }

        // Извлекаем ID карты из URL
        std::string_view id_part(
            target.data() + maps_prefix.size(),
            target.size() - maps_prefix.size()
        );

        return GetMapById_(req, id_part);
    }

    // Маршрут с параметрами: /api/v1/game/records?start=0&maxItems=100
    const std::string records_prefix = "/api/v1/game/records?";
    if (target.size() > records_prefix.size() &&
        target.substr(0, records_prefix.size()) == records_prefix) {
        
        if (req.method() != http::verb::get && req.method() != http::verb::head) {
            return MakeResponse(req, http::status::method_not_allowed,
                "application/json", MakeErrorBody("invalidMethod", 
                "Only 'GET, HEAD' method is expected"), "GET, HEAD");
        }

        // Извлекаем параметры из URL
        std::optional<Response> params_error;
        auto params = ParseRecordsParams_(req, params_error);
        if (params_error) 
            return MakeResponse(req, http::status::not_found, 
                "application/json", MakeErrorBody("badRequest", "Malformed query parameter"));
        
        return GetRecords_(req, params->first, params->second);
    }

    // Маршрут не найден
    return MakeResponse(req, http::status::not_found, 
        "application/json", MakeErrorBody("badRequest", "Bad request"));
}

// Эндпоинты:

// GET /api/v1/maps - краткий список всех карт
Response ApiHandler::GetMaps_(const Request& req) const {
    return MakeResponse(req, http::status::ok, 
        "application/json", application_.SerializedMapList());
}

// GET /api/v1/game/records - список рекордсменов
Response ApiHandler::GetRecords_(const Request& req, int offset, int limit) const {
    return MakeResponse(req, http::status::ok, 
        "application/json", 
        application_.SerializedRecords(offset, limit)
    );
}

// GET /api/v1/maps/{id} - детальная информация о карте
Response ApiHandler::GetMapById_(const Request& req, std::string_view id) const {
    
    model::Map::Id map_id{std::string(id)};
    const model::Map* map = application_.GetGame().FindMap(map_id);
    if (!map) {
        return MakeResponse(req, http::status::not_found, 
            "application/json", MakeErrorBody("mapNotFound", "Map not found"));
    }

    return MakeResponse(req, http::status::ok, 
        "application/json", application_.SerializedMap(*map));
}

// GET /api/v1/game/players - список игроков
Response ApiHandler::GetPlayers_(const Request& req) const {
    return MakeResponse(req, http::status::ok, 
        "application/json", application_.SerializedPlayersList());
}

// POST /api/v1/game/join
Response ApiHandler::PostJoinGame_(const Request& req) {
    // Валидация JSON-объекта
    std::optional<Response> json_error;
    auto doc_opt = ValidateObject_(req, json_error);
    if (json_error) return *json_error;

    auto obj = doc_opt->as_object();
    
    auto* user_name = obj.if_contains("userName");
    auto* map_id = obj.if_contains("mapId");

    if (!user_name || !map_id
        || !user_name->is_string() || !map_id->is_string()) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument",
                "Missing or invalid fields 'userName' or 'mapId'"));
    }

    std::string user_name_str(user_name->as_string());
    if (user_name_str.empty()) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Invalid name"));
    }

    std::string map_id_str(map_id->as_string());
    model::Map::Id mapId{map_id_str};
    const model::Map* map = application_.GetGame().FindMap(mapId);
    if (!map) {
        return MakeResponse(req, http::status::not_found,
            "application/json", MakeErrorBody("mapNotFound", "Map not found"));
    }

    auto join_result = application_.JoinGame(user_name_str, mapId);
    if (!join_result) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("internalError", 
                "Player already exists or map not found"));
    }

    boost::json::object response_obj;
        response_obj["authToken"] = join_result->auth_token;
        response_obj["playerId"] = join_result->player_id;

    return MakeResponse(req, http::status::ok,
        "application/json", boost::json::serialize(response_obj));
}

// GET /api/v1/game/state HTTP/1.1
Response ApiHandler::GetGameState_(const Request& req) const {
    return MakeResponse(req, http::status::ok,
        "application/json", application_.SerializedGameState());
}

// POST /api/v1/game/player/action
Response ApiHandler::PostGameAction_(const Request& req) {
    // Валидация JSON-объекта
    std::optional<Response> json_error;
    auto doc_opt = ValidateObject_(req, json_error);
    if (json_error) return *json_error;

    auto obj = doc_opt->as_object();
    auto* move_obj = obj.if_contains("move");
    if (!move_obj || !move_obj->is_string()) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Missing or invalid field 'move'"));
    }

    std::string move_str(move_obj->as_string());
    model::Action action = model::Action::UNDEFINED;
    if (move_str == "L") action = model::Action::LEFT;
    else if (move_str == "R") action = model::Action::RIGHT;
    else if (move_str == "U") action = model::Action::UP;
    else if (move_str == "D") action = model::Action::DOWN;
    else if (move_str == "")  action = model::Action::STOP;
    if (action == model::Action::UNDEFINED) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Failed to parse action"));
    }

    app::Session* session = application_.GetSessionByToken(RetriveToken(req));
    if (session) application_.RunAction(session, action);

    return MakeResponse(req, http::status::ok, "application/json", "{}");
}

// POST /api/v1/game/tick
Response ApiHandler::PostGameTick_(const Request& req) {
    // Валидация JSON-объекта
    std::optional<Response> json_error;
    auto doc_opt = ValidateObject_(req, json_error);
    if (json_error) return *json_error;

    auto obj = doc_opt->as_object();
    auto* time_delta_obj = obj.if_contains("timeDelta"); // timeDelta в миллисекундах
    if (!time_delta_obj || !time_delta_obj->is_int64()) {
        return MakeResponse(req, http::status::bad_request,
            "application/json", MakeErrorBody("invalidArgument", "Missing or invalid field 'timeDelta'"));
    }

    std::chrono::milliseconds time_delta_ms{time_delta_obj->as_int64()};
    application_.Tick(time_delta_ms);

    return MakeResponse(req, http::status::ok, "application/json", "{}");
}

// GET /api/v1/game/sessions/status
Response ApiHandler::GetSessionsStatus_(const Request& req) const {
    application_.SessionsStatus();
    return MakeResponse(req, http::status::ok, "application/json", "{}");
}

// GET /api/v1/game/maps/status
Response ApiHandler::GetMapsStatus_(const Request& req) const {
    application_.MapsStatus();
    return MakeResponse(req, http::status::ok, "application/json", "{}");
}

}  // namespace app::routing
