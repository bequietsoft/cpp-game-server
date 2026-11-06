#pragma once

#include "game.h"
#include "tags.h"
#include "model/model.h"
#include "extra_data.h"

#include <boost/json.hpp>
#include <iostream>
#include <fstream>
#include <string>
#include <optional>
#include <random>
#include <filesystem>

namespace loader {

namespace json = boost::json;
using namespace std::literals;

const double DEFAULT_DOG_SPEED = 1.0;
const double DEFAULT_LOOT_GENERATOR_PERIOD = 5.0;
const double DEFAULT_LOOT_GENERATOR_PROBALITY = 0.5;
const double DEFAULT_BAG_CAPACITY = 3;
const double DEFAULT_DOG_RETIREMENT_TIME = 60;

// Парсеры
namespace parse {

std::string GetString(const json::object& obj, json::string_view key) {
    if (!obj.contains(key)) {
        throw std::runtime_error("Missing required field: " + std::string(key));
    }
    return static_cast<std::string>(obj.at(key).as_string());
}

int GetInt(const json::object& obj, json::string_view key) {
    if (!obj.contains(key)) {
        throw std::runtime_error("Missing required field: " + std::string(key));
    }
    return static_cast<int>(obj.at(key).as_int64());
}

double GetDouble(const json::object& obj, json::string_view key) {
    if (!obj.contains(key)) {
        throw std::runtime_error("Missing required field: " + std::string(key));
    }
    return static_cast<double>(obj.at(key).as_double());
}

std::optional<std::string> GetStringOpt(const json::object& obj, json::string_view key) {
    if (!obj.contains(key)) return std::nullopt;
    return static_cast<std::string>(obj.at(key).as_string());
}

std::optional<int> GetIntOpt(const json::object& obj, json::string_view key) {
    if (!obj.contains(key)) return std::nullopt;
    return static_cast<int>(obj.at(key).as_int64());
}

model::Road GetRoad(const json::object& road_obj) {
    int x0 = GetInt(road_obj, tags::road::x0);
    int y0 = GetInt(road_obj, tags::road::y0);

    if (auto x1_ptr = road_obj.if_contains(tags::road::x1)) {
        return model::Road(
            model::Road::HORIZONTAL,
            model::Point{x0, y0},
            x1_ptr->as_int64()
        );
    }

    if (auto y1_ptr = road_obj.if_contains(tags::road::y1)) {
        return model::Road(
            model::Road::VERTICAL,
            model::Point{x0, y0},
            y1_ptr->as_int64()
        );
    }

    throw std::runtime_error("Road parse missing required field x1 or y1");
}

model::Building GetBuilding(const json::object& building_obj) {
    int x = GetInt(building_obj, tags::building::x);
    int y = GetInt(building_obj, tags::building::y);
    int w = GetInt(building_obj, tags::building::width);
    int h = GetInt(building_obj, tags::building::height);

    return model::Building(
        model::Rectangle{
            model::Point{x, y},
            model::Size{w, h}
        }
    );
}

model::Office GetOffice(const json::object& office_obj) {
    std::string id = GetString(office_obj, tags::office::id);
    int x          = GetInt(office_obj, tags::office::x);
    int y          = GetInt(office_obj, tags::office::y);
    int offsetX    = GetInt(office_obj, tags::office::offsetX);
    int offsetY    = GetInt(office_obj, tags::office::offsetY);

    return model::Office(
        model::Office::Id{id},
        model::Point{x, y},
        model::Offset{offsetX, offsetY}
    );
}

LootType GetLootType(const json::object& loot_type_obj) {
    LootType lt;
        lt.name     = GetString(loot_type_obj, tags::loot_types::name);
        lt.file     = GetString(loot_type_obj, tags::loot_types::file);
        lt.type     = GetString(loot_type_obj, tags::loot_types::type);
        lt.rotation = GetIntOpt(loot_type_obj, tags::loot_types::rotation);
        lt.color    = GetStringOpt(loot_type_obj, tags::loot_types::color);
        lt.scale    = GetDouble(loot_type_obj, tags::loot_types::scale);
        lt.value    = GetInt(loot_type_obj, tags::loot_types::value);
    return lt;
}

}  // namespace parse

// Загрузчик
Game LoadGame(const std::filesystem::path& json_path) {

    std::ifstream fs(json_path);
    if (!fs.is_open()) {
        throw std::runtime_error("Cannot open JSON file: " + json_path.string());
    }

    std::stringstream buffer;
    buffer << fs.rdbuf();
    std::string json_str = buffer.str();

    auto json_obj = json::parse(json_str).as_object();

    // Общие параметры (по умолчанию):

    // Скорость собаки
    double default_dog_speed = DEFAULT_DOG_SPEED;
    if (auto obj_ptr = json_obj.if_contains(tags::defaultDogSpeed)) 
        default_dog_speed = obj_ptr->as_double();

    // Параметры генерации игровых объектов
    if (!json_obj.if_contains(tags::lootGeneratorConfig)) {
        throw std::runtime_error(
            "Cannot parse JSON file: " + json_path.string() + 
            " - field \"lootGeneratorConfig\" is missing"
        );
    }
    auto config = json_obj.at(tags::lootGeneratorConfig).as_object();

    double loot_generator_period_sec = DEFAULT_LOOT_GENERATOR_PERIOD;
    double loot_generator_probality = DEFAULT_LOOT_GENERATOR_PROBALITY;
    if (auto obj_ptr = config.if_contains(tags::loot_generator_config::period)) 
        loot_generator_period_sec = obj_ptr->as_double();
    if (auto obj_ptr = config.if_contains(tags::loot_generator_config::probability)) 
        loot_generator_probality = obj_ptr->as_double();
    
    // Вместимость рюзака
    double default_bag_capacity = DEFAULT_BAG_CAPACITY;
    if (auto obj_ptr = json_obj.if_contains(tags::defaultBagCapacity)) 
        default_bag_capacity = obj_ptr->as_double();

    // Время бездействия собаки
    double default_dog_retirement_time_sec = DEFAULT_DOG_RETIREMENT_TIME;
    if (auto obj_ptr = json_obj.if_contains(tags::dogRetirementTime)) 
        default_dog_retirement_time_sec = obj_ptr->as_double();
        
    Game game(
        default_dog_speed, default_bag_capacity, 
        default_dog_retirement_time_sec,
        loot_generator_period_sec, 
        loot_generator_probality
    );

    // Параметры карт:

    if (!json_obj.contains(tags::maps)) {
        throw std::runtime_error(
            "Cannot parse JSON file: " + json_path.string() + " - field \"maps\" is missing"
        );
    }

    auto maps = json_obj.at(tags::maps).as_array();
    for (const auto& map : maps) {
        auto map_obj = map.as_object();

        std::string id   = parse::GetString(map_obj, tags::map::id);
        std::string name = parse::GetString(map_obj, tags::map::name);

        model::Map game_map(model::Map::Id{std::move(id)}, std::move(name));

        // Скорость собаки
        if (auto dogSpeed_ptr = map_obj.if_contains(tags::dogSpeed)) 
            game_map.SetDogSpeed(dogSpeed_ptr->as_double());
        else
            game_map.SetDogSpeed(game.GetDefaultDogSpeed());

        // Вместимость рюзака
        if (auto bagCapacity_ptr = map_obj.if_contains(tags::bagCapacity)) 
            game_map.SetBagCapacity(bagCapacity_ptr->as_uint64());
        else
            game_map.SetBagCapacity(game.GetDefaultBagCapacity());

        // Дороги
        if (auto roads_ptr = map_obj.if_contains(tags::roads)) {
            for (const auto& road : roads_ptr->as_array()) {
                game_map.AddRoad(parse::GetRoad(road.as_object()));
            }
        }

        // Строения
        if (auto buildings_ptr = map_obj.if_contains(tags::buildings)) {
            for (const auto& building : buildings_ptr->as_array()) {
                game_map.AddBuilding(parse::GetBuilding(building.as_object()));
            }
        }

        // Офисы
        if (auto offices_ptr = map_obj.if_contains(tags::offices)) {
            for (const auto& office : offices_ptr->as_array()) {
                game_map.AddOffice(parse::GetOffice(office.as_object()));
            }
        }

        game.AddMap(std::move(game_map));
        
        model::Map* added_map_ptr = game.FindMap(model::Map::Id{id});
        if (!added_map_ptr) {
            throw std::runtime_error("Map was not added successfully");
        }
        
        // Расширенные параметры карт
        app::game::MapExtraData& map_extra_data = game.GetMapExtraData(*added_map_ptr);

        if (auto loots_types_ptr = map_obj.if_contains(tags::lootTypes)) {
            for (const auto& loot_type : loots_types_ptr->as_array()) {
                map_extra_data.emplace_back(
                    parse::GetLootType(loot_type.as_object())
                );
                added_map_ptr->AddLootType();
            }
        }
    }

    return game;
}

}  // namespace loader

