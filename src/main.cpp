#include "app/application.h"
#include "app/game/loader.h"
#include "app/routing/router.h"
#include "app/routing/logger.h"
#include "utils/ticker.h"
#include "boost/threads.h"
#include "boost/command_line.h"
#include "repo/repo.h"

#include <iostream>
#include <filesystem>
#include <optional>

using namespace std::literals;
using namespace app;

int main(int argc, const char* argv[]) {
    // Логгер
    boost::log::InitBoostLog();

    // Парсинг командной строки
    auto cl_vars_opt = command_line::Parse(argc, argv);
    if (!cl_vars_opt.has_value()) return EXIT_SUCCESS; 

    // Переменные окружения
    const char* game_db_url = std::getenv("GAME_DB_URL");
    if (!game_db_url) {
        BOOST_LOG_TRIVIAL(error) << "GAME_DB_URL is not specified";
        return EXIT_FAILURE;
    }
    repo::Database game_db {game_db_url, std::thread::hardware_concurrency()};

    // Параметры коммандной строки
    command_line::vars& cl_vars = *cl_vars_opt;
    const std::filesystem::path config_path = cl_vars["config-file"].as<std::string>();
    const std::filesystem::path static_path = cl_vars["www-root"].as<std::string>();
    const bool randomize_spawn = cl_vars["randomize-spawn-points"].as<bool>();
    const bool debug_mode = cl_vars["tick-period"].as<int>() <= 0;

    try {
        // Загрузка 
        game::Game game = loader::LoadGame(config_path);
        Application application{game, game_db, randomize_spawn};

        // Контекст
        const unsigned num_threads = std::thread::hardware_concurrency();
        net::io_context ioc(num_threads);
        auto api_strand = net::make_strand(ioc);

        // Асинхронный обработчик сигналов SIGINT и SIGTERM
        net::signal_set signals(ioc, SIGINT, SIGTERM);
        signals.async_wait([&ioc](const sys::error_code& ec, 
            [[maybe_unused]] int signal_number) { if (!ec) ioc.stop(); });

        // Маршрутизатор API
        auto api_handler = routing::ApiHandler{application, api_strand, debug_mode};
        auto static_handler = routing::StaticHandler{static_path};
        routing::Router router{api_handler, static_handler};
        LoggingRouter logging_router{std::move(router)};
        
        const auto address = net::ip::make_address("0.0.0.0");
        constexpr net::ip::port_type port = 8080;

        // Запуск сервера
        http_server::ServeHttp(ioc, {address, port},
            [&logging_router](auto&& req, auto&& send, const std::string& ip) {
                logging_router(
                    std::forward<decltype(req)>(req),
                    std::forward<decltype(send)>(send),
                    ip
                );
            });

        json::value start_data{{ "port", port}, {"address", address.to_string()} };
        BOOST_LOG_TRIVIAL(info) 
            << boost::log::add_value(additional_data, start_data) << "server started"sv;

        // Если tick_period задан в командной строке и больше нуля
        if (!debug_mode) {
            // Game::Tick каждые tick_period миллисекунд внутри api_strand
            std::chrono::milliseconds time_delta_ms{cl_vars["tick-period"].as<int>()};
            auto ticker = std::make_shared<utils::Ticker>(api_strand, time_delta_ms,
                [&application](std::chrono::milliseconds delta) { 
                    application.Tick(delta); 
                });
            ticker->Start();
        }

        // Запуск обработки асинхронных операций
        threads::RunWorkers(std::max(1u, num_threads), [&ioc] { ioc.run(); });

        json::value exit_data{ {"code", 0} };
        BOOST_LOG_TRIVIAL(info) 
            << boost::log::add_value(additional_data, exit_data) << "server exited"sv;

    } 
    catch (const std::exception& ex) {
        json::value exit_data{ {"code", EXIT_FAILURE}, {"exception", ex.what()} };
        BOOST_LOG_TRIVIAL(info) 
            << boost::log::add_value(additional_data, exit_data) << "server exited"sv;
        return EXIT_FAILURE;
    } 
    catch (...) {
        json::value exit_data{ {"code", EXIT_FAILURE}, {"exception", "Unknown exception"s} };
        BOOST_LOG_TRIVIAL(info) 
            << boost::log::add_value(additional_data, exit_data) << "server exited"sv;
        return EXIT_FAILURE;
    }
}
