#pragma once

#include <string>
#include <unordered_map>
#include <optional>
#include <vector>
#include <random>
#include <chrono>
#include <stdexcept>
#include <cassert>

// ! должен быть включен после стандарных либ
#include "../../../tagged.h"

namespace app::game::model {

using Dimension = int;
using Coord = Dimension;

struct Point {
    Coord x, y;
};

struct Size {
    Dimension width, height;
};

struct Rectangle {
    Point position;
    Size size;
};

struct Offset {
    Dimension dx, dy;
};

struct Position {
    double x, y;
};

struct Speed {
    double x, y;
};

enum Direction {            WEST, EAST,  NORTH, SOUTH       };
enum Action    { UNDEFINED, LEFT, RIGHT, UP,    DOWN,  STOP };

class Road {
    struct HorizontalTag {
        explicit HorizontalTag() = default;
    };

    struct VerticalTag {
        explicit VerticalTag() = default;
    };

public:
    constexpr static HorizontalTag HORIZONTAL{};
    constexpr static VerticalTag VERTICAL{};

    Road(HorizontalTag, Point start, Coord end_x) noexcept
        : start_{start}
        , end_{end_x, start.y} {
    }

    Road(VerticalTag, Point start, Coord end_y) noexcept
        : start_{start}
        , end_{start.x, end_y} {
    }

    bool IsHorizontal() const noexcept {
        return start_.y == end_.y;
    }

    bool IsVertical() const noexcept {
        return start_.x == end_.x;
    }

    Point GetStart() const noexcept {
        return start_;
    }

    Point GetEnd() const noexcept {
        return end_;
    }

    Position GetRandomPosition() const noexcept {
        std::mt19937 rnd{std::random_device{}()};
        Position position;

        if (IsHorizontal()) {
            double x0 = GetStart().x;
            double x1 = GetEnd().x;
            std::uniform_real_distribution<double> dist(
                std::min(x0, x1), std::max(x0, x1));
            position.x = dist(rnd);
            position.y = static_cast<double>(GetStart().y);
        } else {
            double y0 = GetStart().y;
            double y1 = GetEnd().y;
            std::uniform_real_distribution<double> dist(
                std::min(y0, y1), std::max(y0, y1));
            position.x = static_cast<double>(GetStart().x);
            position.y = dist(rnd);
        }

        return position;
    }

private:
    Point start_;
    Point end_;
};

class Building {
public:
    explicit Building(Rectangle bounds) noexcept
        : bounds_{bounds} {
    }

    const Rectangle& GetBounds() const noexcept {
        return bounds_;
    }

private:
    Rectangle bounds_;
};

class Office {
public:
    using Id = util::Tagged<std::string, Office>;

    Office(Id id, Point position, Offset offset) noexcept
        : id_{std::move(id)}
        , position_{position}
        , offset_{offset} {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    Point GetPosition() const noexcept {
        return position_;
    }

    Offset GetOffset() const noexcept {
        return offset_;
    }

private:
    Id id_;
    Point position_;
    Offset offset_;
};

class Map {
public:
    using LostObjectType = unsigned;
    struct LostObject {
        size_t id;
        LostObjectType type;
        Position pos;
    };

    using Id = util::Tagged<std::string, Map>;
    using Roads = std::vector<Road>;
    using Buildings = std::vector<Building>;
    using Offices = std::vector<Office>;
    using LostObjects = std::vector<LostObject>;

    static constexpr double ROAD_MARGIN = 0.4;

    struct ExpandedRoad {
        double x_min, x_max, y_min, y_max;
    };

    Map(Id id, std::string name) noexcept
        : id_(std::move(id))
        , name_(std::move(name)) {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    const std::string& GetName() const noexcept {
        return name_;
    }

    const Buildings& GetBuildings() const noexcept {
        return buildings_;
    }

    const Roads& GetRoads() const noexcept {
        return roads_;
    }

    const Offices& GetOffices() const noexcept {
        return offices_;
    }

    void AddRoad(const Road& road) {
        roads_.emplace_back(road);

        // Расширенный прямоугольник
        ExpandedRoad er;
        if (road.IsHorizontal()) {
            double x0 = std::min(road.GetStart().x, road.GetEnd().x);
            double x1 = std::max(road.GetStart().x, road.GetEnd().x);
            double y  = road.GetStart().y;
            er = {x0 - ROAD_MARGIN, x1 + ROAD_MARGIN,
                  y  - ROAD_MARGIN, y  + ROAD_MARGIN};
        } else {
            double x  = road.GetStart().x;
            double y0 = std::min(road.GetStart().y, road.GetEnd().y);
            double y1 = std::max(road.GetStart().y, road.GetEnd().y);
            er = {x  - ROAD_MARGIN, x  + ROAD_MARGIN,
                  y0 - ROAD_MARGIN, y1 + ROAD_MARGIN};
        }
        expanded_roads_.push_back(er);
    }

    bool IsOnRoad(double x, double y) const noexcept {
        for (const auto& er : expanded_roads_) {
            if (x >= er.x_min && x <= er.x_max &&
                y >= er.y_min && y <= er.y_max) {
                return true;
            }
        }
        return false;
    }
    
    const std::vector<ExpandedRoad>& GetExpandedRoads() const noexcept {
        return expanded_roads_;
    }

    void AddBuilding(const Building& building) {
        buildings_.emplace_back(building);
    }

    void AddOffice(Office office) {
        if (warehouse_id_to_index_.contains(office.GetId())) {
            throw std::invalid_argument("Duplicate warehouse");
        }

        const size_t index = offices_.size();
        Office& added_office = offices_.emplace_back(std::move(office));
        try {
            warehouse_id_to_index_.emplace(added_office.GetId(), index);
        } catch (...) {
            // Удаляем офис из вектора, если не удалось вставить в unordered_map
            offices_.pop_back();
            throw;
        }
    }

    void SetDogSpeed(double value) { dog_speed = value; }
    double GetDogSpeed() const { return dog_speed; }

    void SetBagCapacity(LostObjectType value) { bag_capacity = value; }
    LostObjectType GetBagCapacity() const { return bag_capacity; }

    LostObjectType GetLootTypesCount() const noexcept { return loot_types_count_; }
    void SetLootTypesCount(LostObjectType count) { loot_types_count_ = count; }
    void AddLootType() { loot_types_count_ += 1; }

    size_t GetLootersCount() const noexcept { return looters_count_; }
    void SetLootersCount(size_t looters_count) { looters_count_ = looters_count; }
    void AddLooter() { looters_count_ += 1; }

    const LostObjects& GetLostObjects() const { return lost_objects_; }
    LostObjects& GetLostObjects() { return lost_objects_; }

    void AddLostObject(LostObjectType type_index, Position pos) {
        LostObject lo;
            lo.id = GenerateUniqueId();
            lo.type = type_index;
            lo.pos = pos;

        size_t index = lost_objects_.size();
        lost_objects_.push_back(std::move(lo));

        id_to_lost_object_index_[lost_objects_[index].id] = index;
    }

    void RemoveLostObjectById(size_t id) {
        auto it = id_to_lost_object_index_.find(id);
        if (it == id_to_lost_object_index_.end()) {
            return; // предмета нет, ничего не делаем
        }

        size_t idx_to_remove = it->second;

        // Если удаляем не последний элемент - делаем swap-with-back
        if (idx_to_remove != lost_objects_.size() - 1) {
            LostObject& last_obj = lost_objects_.back();
            lost_objects_[idx_to_remove] = std::move(last_obj);
            // обновляем индекс для того, кто переехал с конца
            id_to_lost_object_index_[last_obj.id] = idx_to_remove;
        }

        // Удаляем последний элемент (в обоих случаях)
        lost_objects_.pop_back();

        // Удаляем запись из мапы
        id_to_lost_object_index_.erase(it);
    }
    
private:
    using OfficeIdToIndex = 
        std::unordered_map<Office::Id, LostObjectType, util::TaggedHasher<Office::Id>>;

    Id id_;
    std::string name_;
    Roads roads_;
    Buildings buildings_;

    OfficeIdToIndex warehouse_id_to_index_;
    Offices offices_;

    size_t looters_count_ = 0;
    LostObjectType loot_types_count_ = 0;
    LostObjects lost_objects_;
    std::unordered_map<uint64_t, size_t> id_to_lost_object_index_;

    double dog_speed = 1.0;
    LostObjectType bag_capacity;

    std::vector<ExpandedRoad> expanded_roads_;

    uint64_t GenerateUniqueId() {
        // Начинаем с 1, чтобы зарезервировать 0
        static uint64_t next_id = 1; 
        return next_id++;
    }

};

}  // namespace app::game::model
