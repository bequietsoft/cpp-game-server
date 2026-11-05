#include "app/application.h"
#include "app/game/loader.h"
#include "app/routing/router.h"
#include "app/logger.h"
#include "ticker.h"

#include "repo/repo.h"

#include <boost/program_options.hpp>
#include <boost/asio/signal_set.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/beast.hpp>

#include <iostream>
#include <filesystem>
#include <optional>
#include <thread>

using namespace std::literals;
using namespace app;

namespace net = boost::asio;
namespace sys = boost::system;
namespace beast = boost::beast;
namespace http = beast::http;

namespace {

// Запускает функцию fn на n потоках, включая текущий
template <typename Fn>
void RunWorkers(unsigned n, const Fn& fn) {
    n = std::max(1u, n);
    std::vector<std::jthread> workers;
    workers.reserve(n - 1);
    // Запускаем n-1 рабочих потоков, выполняющих функцию fn
    while (--n) {
        workers.emplace_back(fn);
    }
    fn();
}

}  // namespace

namespace command_line {

// Результат парсинга коммандной строки
struct Args {
    int tick_period;
    std::string config_path;
    std::string www_root;
    bool randomize_spawn_points;
};

namespace po = boost::program_options;
using vars = po::variables_map;

void PrintHelp(const po::options_description& desc, std::ostream& os = std::cout) {
    os << "Game server"sv << std::endl
       << "Usage: game_server [options]"sv << std::endl
       << desc << std::endl;
}

// Парсинг коммандной строки
[[nodiscard]] std::optional<vars> Parse(int argc, const char* const argv[]) {
    
    po::options_description desc{"Allowed options:"s};

    Args args;
    desc.add_options()
        ("help,h", "produce help message")

        ("tick-period,t", po::value(&args.tick_period)->value_name("milliseconds"s)->
            default_value(0), "set tick period")

        ("config-file,c", po::value(&args.config_path)->value_name("file"s), "set config file path")

        ("www-root,w", po::value(&args.www_root)->value_name("dir"s), "set static files root")

        ("randomize-spawn-points", po::bool_switch(&args.randomize_spawn_points)->
            default_value(false), "spawn dogs at random positions");
    
    vars vm;

    // Запуск без параметров — выводим справку и выходим
    if (argc <= 1) {
        PrintHelp(desc);
        return std::nullopt;
    }

    try {
        po::store(po::parse_command_line(argc, argv, desc), vm);
        po::notify(vm);
    } catch (const std::exception& ex) {
        // Неизвестный ключ, неверный формат значения и т.п.
        std::cerr << "Command line error: "sv << ex.what() << std::endl;
        PrintHelp(desc, std::cerr);
        return std::nullopt;
    }

    // Справка по явному запросу
    if (vm.contains("help"s)) {
        PrintHelp(desc);
        return std::nullopt;
    }

    // Проверяем наличие обязательных опций
    if (!vm.contains("config-file"s)) {
        throw std::runtime_error("Config file have not been specified"s);
    }

    if (!vm.contains("www-root"s)) {
        throw std::runtime_error("WWW-root directory is not specified"s);
    }

    // Валидация путей
    const std::filesystem::path config_path = vm["config-file"].as<std::string>();
    if (!std::filesystem::exists(config_path)) {
        throw std::runtime_error("Config file not found: "s + config_path.string());
    }

    const std::filesystem::path static_dir = vm["www-root"].as<std::string>();
    if (!std::filesystem::exists(static_dir) || !std::filesystem::is_directory(static_dir)) {
        throw std::runtime_error("Static directory not found: "s + static_dir.string());
    }

    return vm;
}

} //namespace command_line

int main(int argc, const char* argv[]) {
    // Логгер
    boost::log::InitBoostLog();

    // Парсинг командной строки
    auto cl_vars_opt = command_line::Parse(argc, argv);
    // без параметров - вывод справки и выход 
    if (!cl_vars_opt.has_value()) return EXIT_SUCCESS; 

    // Переменные окружения
    const char* game_db_url = std::getenv("GAME_DB_URL");
    if (!game_db_url) {
        BOOST_LOG_TRIVIAL(error) << "GAME_DB_URL is not specified";
        return EXIT_FAILURE;
    }
    repo::Database game_db {game_db_url, std::thread::hardware_concurrency()};

    // Параметры
    command_line::vars& cl_vars = *cl_vars_opt;
    const std::filesystem::path config_path = cl_vars["config-file"].as<std::string>();
    const std::filesystem::path static_path = cl_vars["www-root"].as<std::string>();
    const bool randomize_spawn = cl_vars["randomize-spawn-points"].as<bool>();
    const bool debug_mode = cl_vars["tick-period"].as<int>() <= 0;

    try {
        // Загрузка 
        game::Game game = game::LoadGame(config_path);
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
            auto ticker = std::make_shared<Ticker>(api_strand, time_delta_ms,
                [&application](std::chrono::milliseconds delta) { 
                    application.Tick(delta); 
                });
            ticker->Start();
        }

        // Запуск обработки асинхронных операций
        RunWorkers(std::max(1u, num_threads), [&ioc] { ioc.run(); });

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
