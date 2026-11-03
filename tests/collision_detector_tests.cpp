// Тесты функции collision_detector::FindGatherEvents

#define _USE_MATH_DEFINES

#include <catch2/catch_all.hpp>
#include <vector>
#include <cmath>
#include <algorithm>

#include "../src/app/game/collision_detector.h"

using namespace collision_detector;

// Мок
class TestProvider : public ItemGathererProvider {
public:
    TestProvider(std::vector<Item> items, std::vector<Gatherer> gatherers)
        : items_(std::move(items)), gatherers_(std::move(gatherers)) {}

    size_t ItemsCount() const override { return items_.size(); }
    Item GetItem(size_t idx) const override { return items_[idx]; }

    size_t GatherersCount() const override { return gatherers_.size(); }
    Gatherer GetGatherer(size_t idx) const override { return gatherers_[idx]; }

private:
    std::vector<Item> items_;
    std::vector<Gatherer> gatherers_;
};

// Вспомогательная функция сортироваки событий
void TestSortEventsByTime(std::vector<GatheringEvent>& events) {
    std::sort(events.begin(), events.end(), [](const auto& a, const auto& b) {
        return a.time < b.time;
    });
}

// Матчер для сравнения double
using Catch::Matchers::WithinAbs;

SCENARIO("Функция не детектирует все события столкновений") {
    GIVEN("Два предмета и один собиратель, движущийся прямо к ним") {
        // Предметы: (0, 0) и (10, 0), ширина 1.0 (радиус ~0.5)
        std::vector<Item> items = {
            {{0.0, 0.0}, 1.0},
            {{10.0, 0.0}, 1.0}
        };

        // Собиратель: движется из (-5, 0) в (15, 0), ширина 1.0
        // Он должен задеть оба предмета.
        std::vector<Gatherer> gatherers = {
            {{-5.0, 0.0}, {15.0, 0.0}, 1.0}
        };

        TestProvider provider(items, gatherers);

        WHEN("вызываем функцию поиска событий") {
            auto events = FindGatherEvents(provider);

            THEN("должно быть найдено ровно 2 события") {
                CHECK(events.size() == 2);
            }

            AND_THEN("события должны быть отсортированы по времени") {
                TestSortEventsByTime(events);
                // Первое событие должно быть ближе к началу (предмет 0)
                CHECK(events[0].item_id == 0);
                CHECK(events[1].item_id == 1);
            }

            AND_THEN("время первого события должно быть ~0.25 (пройдено 5 из 20 единиц пути)") {
                // Расстояние от старта (-5) до предмета (0) = 5. Длина пути = 20.
                double expected_time = 5.0 / 20.0; 
                CHECK_THAT(events[0].time, WithinAbs(expected_time, 1e-10));
            }

            AND_THEN("квадрат расстояния должен быть равен 0 (предмет на линии движения)") {
                CHECK_THAT(events[0].sq_distance, WithinAbs(0.0, 1e-10));
                CHECK_THAT(events[1].sq_distance, WithinAbs(0.0, 1e-10));
            }
        }
    }
}

SCENARIO("Собиратель не сталкивается с предметами, если они далеко") {
    GIVEN("Предмет далеко от траектории движения") {
        std::vector<Item> items = {{{100.0, 100.0}, 1.0}};
        std::vector<Gatherer> gatherers = {{{0.0, 0.0}, {10.0, 0.0}, 1.0}};

        TestProvider provider(items, gatherers);

        WHEN("вызываем функцию") {
            auto events = FindGatherEvents(provider);

            THEN("список событий должен быть пустым") {
                CHECK(events.empty());
            }
        }
    }
}

SCENARIO("Обработка случая, когда собиратель не двигается") {
    GIVEN("Собиратель стоит на месте (start == end)") {
        std::vector<Item> items = {{{0.0, 0.0}, 1.0}};
        // start_pos и end_pos одинаковы
        std::vector<Gatherer> gatherers = {{{5.0, 5.0}, {5.0, 5.0}, 1.0}};

        TestProvider provider(items, gatherers);

        WHEN("вызываем функцию") {
            auto events = FindGatherEvents(provider);

            THEN("столкновений не должно быть, даже если предмет рядом") {
                // По условию задачи: "Если объект не переместился, считайте, что он не совершил столкновений"
                CHECK(events.empty());
            }
        }
    }
}

SCENARIO("Проверка точности вычислений с плавающей точкой") {
    GIVEN("Сложная геометрия с нецелыми координатами") {
        // Предмет чуть в стороне от идеальной линии, но в пределах радиуса
        // Радиус собирателя 1.0, радиус предмета 1.0. Сумма радиусов = 2.0.
        // Смещение по Y = 1.9 (меньше 2.0, значит пересечение есть)
        std::vector<Item> items = {{{5.0, 1.9}, 1.0}}; 
        
        // Движение из (0,0) в (10,0). Длина пути 10.
        // Проекция предмета на путь находится в точке x=5. Время = 0.5.
        std::vector<Gatherer> gatherers = {{{0.0, 0.0}, {10.0, 0.0}, 1.0}};

        TestProvider provider(items, gatherers);

        WHEN("вызываем функцию") {
            auto events = FindGatherEvents(provider);

            THEN("найдено одно событие") {
                CHECK(events.size() == 1);
                
                // Проверка времени
                CHECK_THAT(events[0].time, WithinAbs(0.5, 1e-10));

                // Проверка квадрата расстояния. 
                // Расстояние до линии = 1.9. sq_distance = 1.9^2 = 3.61
                double dist_to_line = 1.9;
                double expected_sq_dist = dist_to_line * dist_to_line;
                
                CHECK_THAT(events[0].sq_distance, WithinAbs(expected_sq_dist, 1e-10));
            }
        }
    }
}

SCENARIO("Несколько собирателей и предметов одновременно") {
    GIVEN("Сетка из собирателей и предметов") {
        // Предметы
        std::vector<Item> items = {
            {{0.0, 0.0}, 1.0}, // Item 0
            {{10.0, 0.0}, 1.0} // Item 1
        };

        // Собиратели
        // Gatherer 0: движется к Item 0
        // Gatherer 1: движется мимо Item 1 (не задевает)
        std::vector<Gatherer> gatherers = {
            {{-5.0, 0.0}, {5.0, 0.0}, 1.0},   // Hit Item 0
            {{0.0, 10.0}, {0.0, 20.0}, 1.0}   // Far from items
        };

        TestProvider provider(items, gatherers);

        WHEN("вызываем функцию") {
            auto events = FindGatherEvents(provider);

            THEN("найдено ровно одно событие (только первое столкновение)") {
                CHECK(events.size() == 1);
                
                const auto& e = events[0];
                CHECK(e.item_id == 0);
                CHECK(e.gatherer_id == 0);
            }
        }
    }
}
