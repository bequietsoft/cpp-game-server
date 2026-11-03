#pragma once

#include "geom.h"

#include <algorithm>
#include <vector>
// #include <cassert>

namespace collision_detector {

struct CollectionResult {
    // квадрат расстояния до точки
    double sq_distance;
    // доля пройденного отрезка
    double proj_ratio;

    bool IsCollected(double collect_radius) const {
        return 
            proj_ratio >= 0 && proj_ratio <= 1 && 
            sq_distance <= collect_radius * collect_radius;
    }
};

struct Item {
    geom::Point2D position;
    double width;
};

struct Gatherer {
    geom::Point2D start_pos;
    geom::Point2D end_pos;
    double width;
};

class ItemGathererProvider {
protected:
    ~ItemGathererProvider() = default;

public:
    virtual size_t ItemsCount() const = 0;
    virtual Item GetItem(size_t idx) const = 0;
    virtual size_t GatherersCount() const = 0;
    virtual Gatherer GetGatherer(size_t idx) const = 0;
};

struct GatheringEvent {
    size_t item_id;
    size_t gatherer_id;
    double sq_distance;
    double time;
};


// Сбор предметов
CollectionResult Collect(geom::Point2D a, geom::Point2D b, geom::Point2D c) {
    const double v_x = b.x - a.x;
    const double v_y = b.y - a.y;
    const double v_len2 = v_x * v_x + v_y * v_y;

    // Если отрезок вырожден, считаем, что столкновения нет
    if (v_len2 == 0.0) {
        return CollectionResult{std::numeric_limits<double>::infinity(), 0.0};
    }

    const double u_x = c.x - a.x;
    const double u_y = c.y - a.y;
    const double u_dot_v = u_x * v_x + u_y * v_y;
    const double u_len2 = u_x * u_x + u_y * u_y;

    const double proj_ratio = u_dot_v / v_len2;
    const double sq_distance = u_len2 - (u_dot_v * u_dot_v) / v_len2;

    return CollectionResult{sq_distance, proj_ratio};
}

// Достижение офиса
CollectionResult ReachOffice(geom::Point2D a, geom::Point2D b, geom::Point2D c) {
    const double v_x = b.x - a.x;
    const double v_y = b.y - a.y;
    const double v_len2 = v_x * v_x + v_y * v_y;

    // Если игрок не двигался — коллизии по отрезку нет
    if (v_len2 == 0.0) {
        return {std::numeric_limits<double>::infinity(), 0.0};
    }

    const double u_x = c.x - a.x;
    const double u_y = c.y - a.y;

    const double u_dot_v = u_x * v_x + u_y * v_y;
    const double proj_ratio = u_dot_v / v_len2;

    // Квадрат расстояния от точки c до отрезка ab
    const double sq_distance = (u_x * u_x + u_y * u_y) - (u_dot_v * u_dot_v) / v_len2;

    return {sq_distance, proj_ratio};
}

// Вспомогательная функция сортироваки событий
void SortEventsByTime(std::vector<GatheringEvent>& events) {
    std::sort(events.begin(), events.end(), 
        [](const auto& a, const auto& b) {
            return a.time < b.time;
        }
    );
}

// Сбор объектов
std::vector<GatheringEvent> FindGatherEvents(const ItemGathererProvider& provider) {
    std::vector<GatheringEvent> events;

    // перебор всех собирателей
    for (size_t gatherer_id = 0; gatherer_id < provider.GatherersCount(); ++gatherer_id) {
        const Gatherer& gatherer = provider.GetGatherer(gatherer_id);

        const geom::Point2D& start =  gatherer.start_pos;
        const geom::Point2D& end   =  gatherer.end_pos;

        // собиратель не сдвинулся - выход
        if ((start.x == end.x) && (start.y == end.y)) continue;

        // перебор лута
        for (size_t item_id = 0; item_id < provider.ItemsCount(); ++item_id) {
            const Item& item = provider.GetItem(item_id);
            
            // Получаем квадрат расстояние до предмета и
            // доля пройденного отрезка
            auto collect_result = Collect(start, end, item.position);

            if (collect_result.IsCollected(gatherer.width + item.width)) {
                GatheringEvent event;
                    event.item_id = item_id;
                    event.gatherer_id = gatherer_id;
                    event.sq_distance = collect_result.sq_distance;
                    event.time = collect_result.proj_ratio;
                events.push_back(event);
            }
        }
    }

    // Сортировка и возврат набора событий подбора
    SortEventsByTime(events);
    return events;
}

}  // namespace collision_detector