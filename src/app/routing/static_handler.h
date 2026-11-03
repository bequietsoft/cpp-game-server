#pragma once

#include <iostream>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace app::routing {

// MIME-типы статики
static const std::unordered_map<std::string, std::string> mime_types_ = {
    {".htm",  "text/html"},
    {".html", "text/html"},
    {".css",  "text/css"},
    {".js",   "application/javascript"},
    {".svg",  "image/svg+xml"},
    {".png",  "image/png"},
    {".jpg",  "image/jpeg"},
    {".jpeg", "image/jpeg"},
    {".json", "application/json"},
    {".txt",  "text/plain"},
    {".ico",  "image/x-icon"},
};

class StaticHandler {
public:
    explicit StaticHandler(fs::path static_path)
        : static_path_{fs::absolute(static_path)} {}

    StaticHandler(const StaticHandler&) = delete;
    StaticHandler& operator=(const StaticHandler&) = delete;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req, Send&& send) {
        send(std::move(HandleRequest_(std::move(req))));
    }

private:
    fs::path static_path_;

    Response HandleRequest_(Request&& req) {
        // Разрешаем только GET и HEAD
        if (req.method() != http::verb::get && req.method() != http::verb::head) {
            Response res = MakeResponse(req, http::status::method_not_allowed, 
                "application/json", MakeErrorBody("methodNotAllowed", "Method Not Allowed"));
                res.set(http::field::allow, "GET, HEAD");
            return res;
        }

        // Декодируем URI
        auto target = req.target();
        std::string decoded = DecodeUriPath_(req.target());

        // Нормализуем index
        if (decoded == "/") {
            decoded = "/index.html";
        }

        // Убираем начальный слэш, чтобы склеить с static_path_
        if (!decoded.empty() && decoded[0] == '/') {
            decoded = decoded.substr(1);
        }

        fs::path file_path = static_path_ / decoded;

        // Защита от выхода за пределы static/
        if (!IsSubPath_(file_path, static_path_)) {
            return MakeResponse(req, http::status::method_not_allowed, 
                "application/json", MakeErrorBody("badRequest", "Path traversal attempt detected"));
        }

        if (!fs::exists(file_path) || !fs::is_regular_file(file_path)) {
            return MakeResponse(req, http::status::not_found, 
                "text/plain", "File not found");
        }

        // Читаем файл
        std::ifstream ifs(file_path, std::ios::binary);
        if (!ifs.is_open()) {
            return MakeResponse(req, http::status::internal_server_error, 
                "text/plain", "Cannot open file");
        }
        std::string body((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());

        // MIME-тип
        std::string ext = file_path.extension().string();
        std::string mime = GetMimeTypeByExtension_(ext);

        Response res = MakeResponse(req, http::status::ok, mime, body);
        if (req.method() == http::verb::head) res.body().clear();
        return res;
    }

    std::string GetMimeTypeByExtension_(std::string_view ext) {
        std::string lower;
        lower.reserve(ext.size());
        for (char c : ext) 
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));

        auto it = mime_types_.find(lower);
        return (it != mime_types_.end()) ? it->second : "application/octet-stream";
    }

    // Путь path находится внутри base (защита от ../../)
    bool IsSubPath_(const fs::path& path, const fs::path& base) {
        fs::path p = fs::weakly_canonical(path);
        fs::path b = fs::weakly_canonical(base);

        // Сравниваем по компонентам
        auto bi = b.begin();
        auto pi = p.begin();
        while (bi != b.end() && pi != p.end()) {
            if (*pi != *bi) {
                return false;
            }
            ++bi;
            ++pi;
        }
        return bi == b.end();
    }

    // Декодирует URI-путь
    std::string DecodeUriPath_(boost::beast::string_view target) {
        std::string res = "";
        res.reserve(target.size());

        auto it = target.begin();
        while (it != target.end()) {
            unsigned char c = *it;

            if (c == '?' || c == '#') {
                res.append(it, target.end());
                break;
            }

            if (c == '%' && std::distance(it, target.end()) >= 3) {
                // Проверяем, что дальше идут два hex-символа
                auto p1 = std::next(it);
                auto p2 = std::next(p1);

                if (std::isxdigit(*p1) && std::isxdigit(*p2)) {
                    int hi = std::isdigit(*p1) ? (*p1 - '0') : (std::tolower(*p1) - 'a' + 10);
                    int lo = std::isdigit(*p2) ? (*p2 - '0') : (std::tolower(*p2) - 'a' + 10);

                    unsigned char decoded = static_cast<unsigned char>((hi << 4) | lo);
                    res.push_back(decoded);
                    it = std::next(p2);
                    continue;
                }
            }

            // Если не удалось декодировать %XX, копируем символ
            res.push_back(c);
            ++it;
        }
        return res;
    }
};

} // namespace app::routing
