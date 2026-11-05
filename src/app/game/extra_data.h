#pragma once

#include <string>
#include <optional>

namespace app::game {

struct LootType {
    std::string name;
    std::string file;
    std::string type;
    std::optional<int> rotation;
    std::optional<std::string> color;
    double scale;
    int value;
};

struct Record {
    std::string name;
    int score;
    long play_time_sec;
};

}