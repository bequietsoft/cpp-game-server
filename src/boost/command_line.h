#pragma once

#include <boost/program_options.hpp>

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