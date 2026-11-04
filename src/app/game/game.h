#pragma once

#include "extra_data.h"
#include "loot_generator.h"
#include "tags.h"
#include "model/model.h"

using namespace app::game::model;

#include <iostream>

namespace app::game {

using MapIdHasher = util::TaggedHasher<model::Map::Id>;
using Maps = std::vector<model::Map>;
using MapExtraData = std::vector<LootType>;

// Фасад сценариев игры
class Game {
public:
    Game() = delete;
    explicit Game(double default_dog_speed,
                  size_t default_bag_capacity,
                  double dog_retirement_time_sec,
                  double loot_gen_period_sec,
                  double loot_gen_probability,
                  bool randomize_spawn = false)
        : randomize_spawn_points_{randomize_spawn}
        , default_dog_speed_{default_dog_speed}
        , default_bag_capacity_{static_cast<size_t>(default_bag_capacity)}
        , dog_retirement_time_ms_{static_cast<size_t>(dog_retirement_time_sec * 1000.0)}
        , loot_generator_(
            std::chrono::milliseconds(static_cast<int>(loot_gen_period_sec * 1000.0)),
            loot_gen_probability
        ) {}


    void AddMap(model::Map map) {
        using namespace std::literals;

        const size_t index = maps_.size();
        if (auto [it, inserted] = map_id_to_index_.emplace(map.GetId(), index); !inserted) {
            throw std::invalid_argument("Map with id "s + *map.GetId() + " already exists"s);
        } else {
            try {
                maps_.emplace_back(std::move(map));
            } catch (...) {
                map_id_to_index_.erase(it);
                throw;
            }
        }
    }

    const Maps& GetMaps() const noexcept {
        return maps_;
    }

    Maps& GetMaps() noexcept {
        return maps_;
    }

    const model::Map* FindMap(const model::Map::Id& id) const noexcept {
        if (auto it = map_id_to_index_.find(id); it != map_id_to_index_.end()) {
            return &maps_.at(it->second);
        }
        return nullptr;
    }

    model::Map* FindMap(const model::Map::Id& id) noexcept {
        if (auto it = map_id_to_index_.find(id); it != map_id_to_index_.end()) {
            return &maps_.at(it->second);
        }
        return nullptr;
    }

    void SetDogRetirementTime(size_t value) { dog_retirement_time_ms_ = value; }
    size_t GetDogRetirementTime() const { return dog_retirement_time_ms_; }
    
    void SetDefaultDogSpeed(double value) { default_dog_speed_ = value; }
    double GetDefaultDogSpeed() const { return default_dog_speed_; }

    void SetDefaultBagCapacity(size_t value) { default_bag_capacity_ = value; }
    size_t GetDefaultBagCapacity() const { return default_bag_capacity_; }

    void SetRandomizeSpawnPoints(bool value) { randomize_spawn_points_ = value; }
    bool GetRandomizeSpawnPoints() const { return randomize_spawn_points_; }

    LootGenerator& GetLootGenerator() { return loot_generator_; }

    model::Position GetRoadPosition(bool randomize_spawn, model::Map::Id map_id) const {
        return randomize_spawn ? 
            GetRandomRoadPosition_(map_id) : GetStartPosition_(map_id);
    }

    MapExtraData& GetMapExtraData(const model::Map& map) {
        return map_extra_data_[map.GetId()];
    }

    const MapExtraData& GetMapExtraData(const model::Map& map) const {
        auto it = map_extra_data_.find(map.GetId());
        if (it == map_extra_data_.end()) {
            throw std::out_of_range("Loot types not found for map: " + *map.GetId());
        }
        return it->second;
    }

    void Status(const std::string& tag) const {
        std::cout << tag << ":\n";

        std::cout << "    Maps: ";
        for (const auto& map : GetMaps()) 
            std::cout << map.GetName() << "; ";
        std::cout << "(tc=" << GetMaps().size() << ")\n";
        
        std::cout << "    Details:\n";
        for (const auto& map : GetMaps()) {
            std::cout << "        " << map.GetName() 
                    << ": lost_objects_count_=" << map.GetLostObjects().size()
                    << ", looters_count_=" << map.GetLootersCount();
            
            std::cout << " [";
            for (const auto& lo : map.GetLostObjects()) {
                std::cout 
                    << "id=" << lo.id << " type=" << lo.type 
                    << " pos=(" << lo.pos.x << "," << lo.pos.y << ") ";
            }
            std::cout << "]";
            std::cout << "\n";
        }
    }
    
private:
    Maps maps_;
    std::unordered_map<model::Map::Id, size_t, MapIdHasher> map_id_to_index_;
    std::unordered_map<model::Map::Id, MapExtraData, MapIdHasher> map_extra_data_;
    
    bool randomize_spawn_points_   = false;
    double default_dog_speed_      = 1.0;
    size_t default_bag_capacity_   = 3;
    size_t dog_retirement_time_ms_ = 60'000;

    LootGenerator loot_generator_;

    // Случайная точка на случайной дороге
    model::Position GetRandomRoadPosition_(model::Map::Id map_id) const {
        const model::Map* map = FindMap(map_id);
        if (!map) return  {0.0, 0.0};

        const model::Map::Roads& roads = map->GetRoads();
        if (roads.empty()) return  {0.0, 0.0};

        std::mt19937 rnd{std::random_device{}()};
        std::uniform_int_distribution<size_t> road_idx(0, roads.size() - 1);
        const model::Road& road = roads[road_idx(rnd)];
        
        return road.GetRandomPosition();
    }

    // Начальная точка первой дороги карты
    model::Position GetStartPosition_(model::Map::Id map_id) const {
        size_t map_index = map_id_to_index_.at(map_id);
        const model::Map& map = maps_[map_index];
        const model::Map::Roads& roads = map.GetRoads();
        if (roads.empty()) return {0.0, 0.0};

        // Берём первую дорогу
        const model::Road& road = roads.front();

        model::Position position;
        if (road.IsHorizontal()) {
            position.x = static_cast<double>(road.GetStart().x);
            position.y = static_cast<double>(road.GetStart().y);
        } else {
            position.x = static_cast<double>(road.GetStart().x);
            position.y = static_cast<double>(road.GetStart().y);
        }
        return position;
    }

};

} // namespace app::game