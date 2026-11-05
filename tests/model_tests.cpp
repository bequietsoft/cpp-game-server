#include "../src/app/game/model/model.h"
#include "../src/app/game/loot_generator.h"

#include <cmath>
#include <vector>
#include <iostream>
#include <catch2/catch_test_macros.hpp>

using namespace app::game::model;
using namespace app::game;

using namespace std::literals;
using TimeInterval = std::chrono::milliseconds;

namespace tests {

Map make_test_map_one_road() {
    Map::Id id("test-map");
    std::string name = "Test Map";
    Map map(std::move(id), std::move(name));
    Point p0{0, 0};
    Point p1{100, 0}; 
    map.AddRoad(Road(Road::HORIZONTAL, p0, p1.x));

    // явно устанавливаем количество типов
    map.SetLootTypesCount(3);

    return map;
}


SCENARIO("Model: loot appears on roads and respects type range") {
    using namespace std::literals;

    GIVEN("a test map with a single road") {
        auto map = make_test_map_one_road();
        const auto& roads = map.GetRoads();
        REQUIRE(roads.size() == 1);
        const Road& road = roads[0];

        GIVEN("a loot generator") {
            constexpr TimeInterval base_interval = 1s;
            // Подбираем значение так, чтобы оно реально приводило к генерации.
            // Если в Generate: if (rand_val < threshold) generate, то тут должно быть < threshold.
            auto always_good = []() { return 0.5; };
            LootGenerator loot_gen{base_interval, 1.0, always_good};

            WHEN("we simulate one tick with more looters than existing loot") {
                unsigned looter_count = 5;
                unsigned loot_count = 2;

                THEN("some new loot is generated") {
                    unsigned generated = loot_gen.Generate(base_interval, loot_count, looter_count);

                    REQUIRE(generated >= 1);

                    const unsigned int num_types = 3;
                    for (unsigned int i = 0; i < generated; ++i) {
                        Map::LostObjectType type = static_cast<Map::LostObjectType>(i % num_types);
                        Position pos = road.GetRandomPosition();
                        map.AddLostObject(type, pos);
                    }

                    const auto& lost_objects = map.GetLostObjects();
                    CHECK(lost_objects.size() == generated);

                    THEN("each loot item lies on the road") {
                        for (const auto& lo : lost_objects) {
                            const Road& r = roads[0];
                            double x0 = static_cast<double>(r.GetStart().x);
                            double y0 = static_cast<double>(r.GetStart().y);
                            double x1 = static_cast<double>(r.GetEnd().x);
                            double y1 = static_cast<double>(r.GetEnd().y);
                            double dx = x1 - x0;
                            double dy = y1 - y0;

                            if (std::abs(dx) > std::abs(dy)) {
                                double t = (lo.pos.x - x0) / dx;
                                double y_on = y0 + t * dy;
                                CHECK(t >= -1e-6);
                                CHECK(t <= 1.0 + 1e-6);
                                CHECK(std::abs(lo.pos.y - y_on) <= 1e-6);
                            } else {
                                double t = (lo.pos.y - y0) / dy;
                                double x_on = x0 + t * dx;
                                CHECK(t >= -1e-6);
                                CHECK(t <= 1.0 + 1e-6);
                                CHECK(std::abs(lo.pos.x - x_on) <= 1e-6);
                            }
                        }
                    }

                    THEN("each loot type is within [0, num_types-1]") {
                        for (const auto& lo : lost_objects) {
                            unsigned t = static_cast<unsigned>(lo.type);
                            CHECK(t >= 0);
                            CHECK(t < num_types);
                        }
                    }
                }
            }

            WHEN("loot count reaches the number of looters") {
                unsigned looter_count = 3;
                unsigned loot_count = looter_count;

                THEN("no additional loot is generated") {
                    unsigned generated = loot_gen.Generate(base_interval, loot_count, looter_count);
                    CHECK(generated == 0);
                }
            }
        }
    }
}

SCENARIO("Model: time delta scaling behavior") {
    using namespace std::literals;

    GIVEN("a map and a loot generator") {
        auto map = make_test_map_one_road();
        constexpr TimeInterval base_interval = 1s;
        auto always_good = []() { return 0.5; };
        LootGenerator loot_gen{base_interval, 1.0, always_good};

        WHEN("time delta is scaled up") {
            unsigned looter_count = 10;
            unsigned loot_count = 0;

            THEN("more loot is generated for larger time deltas") {
                unsigned gen_1s = loot_gen.Generate(base_interval, loot_count, looter_count);
                unsigned gen_2s = loot_gen.Generate(base_interval * 2, loot_count, looter_count);
                unsigned gen_3s = loot_gen.Generate(base_interval * 3, loot_count, looter_count);

                REQUIRE(gen_1s >= 1);

                // рост должен быть монотонным
                CHECK(gen_2s >= gen_1s);
                CHECK(gen_3s >= gen_2s);
            }
        }
    }
}

} // namespace tests