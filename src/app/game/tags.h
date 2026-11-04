#pragma once

#include <boost/json.hpp>

namespace json = boost::json;

namespace app::game::tags {

inline constexpr json::string_view maps = "maps";

inline constexpr json::string_view roads = "roads";
inline constexpr json::string_view buildings = "buildings";
inline constexpr json::string_view offices = "offices";

inline constexpr json::string_view defaultDogSpeed = "defaultDogSpeed";
inline constexpr json::string_view dogSpeed = "dogSpeed";
inline constexpr json::string_view lootGeneratorConfig = "lootGeneratorConfig";
inline constexpr json::string_view defaultBagCapacity = "defaultBagCapacity";
inline constexpr json::string_view dogRetirementTime = "dogRetirementTime";
inline constexpr json::string_view bagCapacity = "bagCapacity";

inline constexpr json::string_view lootTypes = "lootTypes";

inline constexpr json::string_view players = "players";
inline constexpr json::string_view lostObjects = "lostObjects";

namespace map {
    inline constexpr json::string_view id   = "id";
    inline constexpr json::string_view name = "name";
}

namespace road {
    inline constexpr json::string_view x0 = "x0";
    inline constexpr json::string_view y0 = "y0";
    inline constexpr json::string_view x1 = "x1";
    inline constexpr json::string_view y1 = "y1";
}

namespace building {
    inline constexpr json::string_view x      = "x";
    inline constexpr json::string_view y      = "y";
    inline constexpr json::string_view width  = "w";
    inline constexpr json::string_view height = "h";
}

namespace office {
    inline constexpr json::string_view id      = "id";
    inline constexpr json::string_view x       = "x";
    inline constexpr json::string_view y       = "y";
    inline constexpr json::string_view offsetX = "offsetX";
    inline constexpr json::string_view offsetY = "offsetY";
}

namespace session {
    inline constexpr json::string_view userName = "userName";
    inline constexpr json::string_view id   = "id";
    inline constexpr json::string_view type = "type";
}

namespace player {
    inline constexpr json::string_view pos   = "pos";
    inline constexpr json::string_view speed = "speed";
    inline constexpr json::string_view dir   = "dir";
    inline constexpr json::string_view bag   = "bag";
    inline constexpr json::string_view score = "score";
}

namespace loot_generator_config {
    inline constexpr json::string_view period      = "period";
    inline constexpr json::string_view probability = "probability";
}

namespace loot_types {
    inline constexpr json::string_view name     = "name";
    inline constexpr json::string_view file     = "file";
    inline constexpr json::string_view type     = "type";
    inline constexpr json::string_view rotation = "rotation";
    inline constexpr json::string_view color    = "color";
    inline constexpr json::string_view scale    = "scale";
    inline constexpr json::string_view value    = "value";
}

namespace lost_object {
    inline constexpr json::string_view type = "type";
    inline constexpr json::string_view pos  = "pos";
}

namespace record {
    inline constexpr json::string_view name     = "name";
    inline constexpr json::string_view score    = "score";
    inline constexpr json::string_view playTime = "playTime";
}

}  // namespace app::game::tags