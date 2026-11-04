#pragma once

#include "game/game.h"
#include "game/collision_detector.h"

#include <boost/json.hpp>
#include <random>
#include <string>
#include <string_view>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <optional>
#include <chrono>
#include <boost/log/trivial.hpp>

const double MIN_SPEED_EPS = 1e-9;

const double ITEM_WIDTH    = 0.0;
const double PLAYER_WIDTH  = 0.6;
const double OFFICE_WIDTH  = 0.5;

const double PLAYER_RADIUS = PLAYER_WIDTH / 2;
const double OFFICE_RADIUS = OFFICE_WIDTH / 2;

const bool RANDOM_LOOT_SPAWN = true;

using namespace app::game;
using namespace collision_detector;
using namespace std::literals;

namespace json = boost::json;

namespace app {

// Сумка
using Bag = std::vector<model::Map::LostObject>;
struct Player {
    Position prev_position;
    Position curr_position;
    Speed speed;
    Direction direction;
    Bag bag;
    int score;
    long play_time_ms;
};

// Учёт токенов
class SessionTokens {
public:
    std::string Generate() {
        return GenerateToken_();
    }

    void Add(const std::string& token, int id) {
        token_to_session_id_[token] = id;
    }

    void Remove(const std::string& token) {
        token_to_session_id_.erase(token);
    }

    std::optional<int> Find(const std::string& token) const {
        auto it = token_to_session_id_.find(token);
        if (it == token_to_session_id_.end()) return std::nullopt;
        return it->second;
    }

private:
    std::unordered_map<std::string, int> token_to_session_id_;

    std::string GenerateToken_() const {
        static std::mt19937_64 gen{std::random_device{}()};
        std::uniform_int_distribution<std::uint64_t> dist;
        auto v1 = dist(gen);
        auto v2 = dist(gen);
        char buf[33];
        std::snprintf(buf, sizeof(buf), "%016llx%016llx",
            (unsigned long long)v1, (unsigned long long)v2);
        return std::string(buf, 32);
    }
};

struct Session {
    std::string UserName;
    std::string AuthToken;
    Map::Id MapId;
    Player player;
};

using Sessions = std::unordered_map<size_t, Session>; // Id -> Session
using ActiveSessions = std::vector<Session*>;
using Records = std::vector<Record>;


// Адаптер коллизий
class MapItemGathererProvider : public collision_detector::ItemGathererProvider {
public:
    explicit MapItemGathererProvider(
        model::Map::LostObjects& lost_objects,
        ActiveSessions& active_sessions) 
        : lost_objects_(lost_objects)
        , active_sessions_(active_sessions) 
        {}

    size_t ItemsCount() const override { return lost_objects_.size(); }
    collision_detector::Item GetItem(size_t i) const override {
        model::Map::LostObject& lo = lost_objects_[i];
        return collision_detector::Item({lo.pos.x, lo.pos.y}, ITEM_WIDTH);
    }

    size_t GatherersCount() const override { return active_sessions_.size(); }
    collision_detector::Gatherer GetGatherer(size_t i) const override {
        Player& p = active_sessions_[i]->player;
        return collision_detector::Gatherer(
            {p.prev_position.x, p.prev_position.y}, 
            {p.curr_position.x, p.curr_position.y}, 
            PLAYER_WIDTH
        );
    }

    model::Map::LostObject& GetLostObject(size_t i) {
        return lost_objects_[i];
    }

    Session& GetGathererSession(size_t i) {
        Session* session = active_sessions_[i];
        return *session;
    }

private:
    model::Map::LostObjects& lost_objects_;
    ActiveSessions& active_sessions_;
};

// Фасад сценариев приложения
class Application {
public:
    explicit Application(Game game, bool randomize_spawn = false)
        : game_{std::move(game)}, randomize_spawn_{randomize_spawn} {}

    struct JoinGameResult { std::string auth_token; int player_id; };
    std::optional<JoinGameResult> JoinGame(const std::string& user_name, const Map::Id& map_id) {
        Map* map = game_.FindMap(map_id);
        if (!map) return std::nullopt;

        std::string token = session_tokens_.Generate();
        int id = AddSession_(user_name, map_id, token, randomize_spawn_);
        session_tokens_.Add(token, id);
        map->AddLooter();
        UpdateLostObjects_(*map, std::chrono::milliseconds(0));
            
        return JoinGameResult{token, id};
    }

    const Game& GetGame() const { return game_; }

    const Sessions& GetSessions() const noexcept { return sessions_; }

    Session* GetSessionByToken(const std::string& token) {
        const auto id_opt = session_tokens_.Find(token);
        if (!id_opt) return nullptr;
        auto it = sessions_.find(static_cast<size_t>(*id_opt));
        return it == sessions_.end() ? nullptr : &it->second;
    }

    const Session* GetSessionByToken(const std::string& token) const {
        const auto id_opt = session_tokens_.Find(token);
        if (!id_opt) return nullptr;
        const auto it = sessions_.find(static_cast<size_t>(*id_opt));
        return it == sessions_.end() ? nullptr : &it->second;
    }

    void RunAction(Session* session, Action action) {
        Player& player = session->player;
        double speed = game_.FindMap(session->MapId)->GetDogSpeed();

        if (action == Action::LEFT) { 
            player.direction = Direction::WEST;
            player.speed = {-speed, 0.0}; 
            return; 
        }

        if (action == Action::RIGHT) { 
            player.direction = Direction::EAST;
            player.speed = {+speed, 0.0}; 
            return; 
        }

        if (action == Action::UP) { 
            player.direction = Direction::NORTH;
            player.speed = {0.0, -speed}; 
            return; 
        }

        if (action == Action::DOWN) { 
            player.direction = Direction::SOUTH;
            player.speed = {0.0, +speed}; 
            return; 
        }

        if (action == Action::STOP)  { 
            player.speed = {0.0, 0.0};    
            return; 
        }
    }
    
    const std::string SerializedMapList() const {
        json::array maps_list_json;
        for (const Map& map : game_.GetMaps()) {
            json::object obj;
                obj[tags::map::id]   = *map.GetId();
                obj[tags::map::name] = map.GetName();
            maps_list_json.push_back(std::move(obj));
        }
        return json::serialize(maps_list_json);
    }

    const std::string SerializedRecords(size_t start, size_t max_items) const {
        //TODO: ЧТЕНИЕ ИЗ БД 
        // ORDER BY score DESC, play_time_ms, name LIMIT ... OFFSET ...
        // и переделать весь код ниже

        // тесты
        // http://127.0.0.1:8080/api/v1/game/records?start=1&maxItems=10
        // http://127.0.0.1:8080/api/v1/game/records?maxItems=101
        // {"code":"badRequest","message":"Bad request"}

        std::vector<Record> records = { 
            { "PLAYER1", 100, 1110000 },
            { "PLAYER1", 300, 2000000 },
            { "PLAYER1", 200,  990000 }
        };
        
        // 1. Элементы массива должны быть отсортированы в порядке уменьшения баллов. 
        // 2. Элементы с одинаковыми баллами должны быть отсортированы в порядке 
        //    увеличения игрового времени. 
        // 3. Элементы с одинаковыми баллами и игровым временем отсортированы по имени 
        //    (в порядке возрастания).
        std::sort(records.begin(), records.end(),
            [](const Record& a, const Record& b) {
                if (a.score != b.score) return a.score > b.score;
                if (a.play_time_sec != b.play_time_sec) return a.play_time_sec < b.play_time_sec;
                return a.name < b.name;
            }
        );
        
        json::array records_list_json;
        // При start за пределами списка - пустой массив []
        if (start < records.size()) {
            const auto first = records.begin() + static_cast<std::ptrdiff_t>(start);
            const auto count = std::min<size_t>(max_items, records.size() - start);
            const auto last  = first + static_cast<std::ptrdiff_t>(count);

            for (auto it = first; it != last; ++it) {
                json::object obj;
                    obj[tags::record::name]     = it->name;
                    obj[tags::record::score]    = it->score;
                    obj[tags::record::playTime] = it->play_time_sec;
                records_list_json.push_back(std::move(obj));
            }
        }

        return json::serialize(records_list_json);
    }

    const std::string SerializedMap(const Map& map) const {

        json::array roads;
        for (const Road& road : map.GetRoads()) {
            json::object obj;
            if (road.IsHorizontal()) {
                obj[tags::road::x0] = road.GetStart().x;
                obj[tags::road::y0] = road.GetStart().y;
                obj[tags::road::x1] = road.GetEnd().x;
            } else {
                obj[tags::road::x0] = road.GetStart().x;
                obj[tags::road::y0] = road.GetStart().y;
                obj[tags::road::y1] = road.GetEnd().y;
            }
            roads.push_back(std::move(obj));
        }
        
        json::array buildings;
        for (const Building& b : map.GetBuildings()) {
            json::object obj;
                obj[tags::building::x]      = b.GetBounds().position.x;
                obj[tags::building::y]      = b.GetBounds().position.y;
                obj[tags::building::width]  = b.GetBounds().size.width;
                obj[tags::building::height] = b.GetBounds().size.height;
            buildings.push_back(std::move(obj));
        }
        
        json::array offices;
        for (const Office& o : map.GetOffices()) {
            json::object obj;
                obj[tags::office::id]      = *o.GetId();
                obj[tags::office::x]       = o.GetPosition().x;
                obj[tags::office::y]       = o.GetPosition().y;
                obj[tags::office::offsetX] = o.GetOffset().dx;
                obj[tags::office::offsetY] = o.GetOffset().dy;
            offices.push_back(std::move(obj));
        }

        json::array loot_types;
        const game::MapExtraData& map_extra_data = game_.GetMapExtraData(map);

        for (const game::LootType& lt : map_extra_data) {
            // BOOST_LOG_TRIVIAL(info) << "DBG SERIALIZATION " 
            //     << map.GetName() << " LootType '" << lt.name << "' has value = " << lt.value;

            json::object obj;
                obj[tags::loot_types::name]     = lt.name;
                obj[tags::loot_types::file]     = lt.file;
                obj[tags::loot_types::type]     = lt.type;
                if (lt.rotation.has_value()) obj[tags::loot_types::rotation] = *lt.rotation;
                if (lt.color.has_value()) obj[tags::loot_types::color] = *lt.color;
                obj[tags::loot_types::scale]    = lt.scale;
                obj[tags::loot_types::value]    = lt.value;
            loot_types.push_back(std::move(obj));
        }

        json::object obj;
            obj[tags::map::id]   = *map.GetId();
            obj[tags::map::name] = map.GetName();
            obj[tags::roads]     = std::move(roads);
            obj[tags::buildings] = std::move(buildings);
            obj[tags::offices]   = std::move(offices);
            obj[tags::lootTypes] = std::move(loot_types);
        
        return json::serialize(obj);
    }

    const std::string SerializedPlayersList() const {
        json::object players_list_json;
        for (const auto& [id, session] : sessions_) {
            json::object obj;
            obj[tags::session::userName] = session.UserName;
            players_list_json[std::to_string(id)] = std::move(obj);
        }
        return json::serialize(players_list_json);
    }
    
    const std::string SerializedGameState() const {
        // Секция players
        boost::json::object players_json;
        for (const auto& [id, session] : sessions_) {

            boost::json::object item;

            boost::json::array pos;
            pos.push_back(session.player.curr_position.x);
            pos.push_back(session.player.curr_position.y);

            boost::json::array speed;
            speed.push_back(session.player.speed.x);
            speed.push_back(session.player.speed.y);

            std::string dir_str;
            switch (session.player.direction) {
                case Direction::NORTH: dir_str = "U"; break;
                case Direction::SOUTH: dir_str = "D"; break;
                case Direction::WEST:  dir_str = "L"; break;
                case Direction::EAST:  dir_str = "R"; break;
            }

            boost::json::array bag;
            for (const auto& lo: session.player.bag) {
                boost::json::object obj;
                    obj[tags::session::id] = lo.id;
                    obj[tags::session::type] = lo.type;
                bag.push_back(obj);
            }

            item[tags::player::pos]   = std::move(pos);
            item[tags::player::speed] = std::move(speed);
            item[tags::player::dir]   = dir_str;
            item[tags::player::bag]   = std::move(bag);
            item[tags::player::score] = session.player.score;

            players_json[std::to_string(id)] = std::move(item);
        }
        
        // Секция lostObjects
        boost::json::object lost_objects_json;
        for (const Map& map : game_.GetMaps()) {
            for (const auto& lo : map.GetLostObjects()) {
                boost::json::object item;
                item[tags::lost_object::type] = static_cast<int>(lo.type);
                boost::json::array pos;
                    pos.push_back(lo.pos.x);
                    pos.push_back(lo.pos.y);
                item[tags::lost_object::pos] = std::move(pos);

                lost_objects_json[std::to_string(lo.id)] = std::move(item);
            } 
        }

        // Сведение
        boost::json::object obj;
            obj[tags::players] = std::move(players_json);
            obj[tags::lostObjects] = std::move(lost_objects_json);
        return json::serialize(obj);
    }

    void Status(const std::string& tag) const {
        std::cout << tag << ":\n";

        std::cout << "    Sessions: ";
        for (const auto& [id, session] : sessions_) { 
            std::cout << id << ": " << session.UserName << "; ";
        }
        std::cout << "(tc=" << sessions_.size() << ")\n";

        game_.Status("    " + tag + "(game)");
    }

    void Tick(std::chrono::milliseconds time_delta_ms) { 
        
        std::unordered_map<model::Map::Id, ActiveSessions, MapIdHasher> active_sessions;

        for (auto it = sessions_.begin(); it != sessions_.end();) {
            Session& session = it->second;
            session.player.play_time_ms += static_cast<long>(time_delta_ms.count());

            const PlayerMovementState state = UpdatePlayerMovement_(session, time_delta_ms);
            if (state == PlayerMovementState::RETIRED) {
                BOOST_LOG_TRIVIAL(debug) 
                    << "################################################\n" 
                    <<  "   " << session.UserName << " retire game\n"
                    << "################################################\n"sv;
                RetireSession_(it++);
                continue;
            } else
            if (state == PlayerMovementState::MOVED) {
                active_sessions[session.MapId].push_back(&session);
            }
            ++it;
        }

        for (auto& map : game_.GetMaps()) {
            UpdateLostObjects_(map, time_delta_ms);
            UpdateGatherers_(map, active_sessions[map.GetId()]);
        }
    }

private:
    enum class TickEventType { Collect, DropAtBase };
    struct TickEvent {
        TickEventType type;
        double proj_ratio;
        size_t gatherer_id;
        size_t target_id;
    };
    using TickEvents = std::vector<TickEvent>;

    Game game_;
    Sessions sessions_;
    SessionTokens session_tokens_;

    const bool randomize_spawn_;

    size_t AddSession_(const std::string& user_name, Map::Id map_id, 
        const std::string& auth_token, bool randomize_spawn) {
        static size_t next_session_id = 0;

        Player player;
            player.curr_position = game_.GetRoadPosition(randomize_spawn_, map_id);
            player.prev_position = player.curr_position;
            player.speed = {0.0, 0.0};
            player.direction = {Direction::NORTH};
            player.score = 0;
            player.play_time_ms = 0;

        Session new_session{
            user_name,
            auth_token,
            map_id,
            player
        };

        BOOST_LOG_TRIVIAL(debug) 
            << "################################################\n" 
            <<  "   " << new_session.UserName << " join the game\n"
            << "################################################\n"sv;

        sessions_.emplace(next_session_id, std::move(new_session));
        return next_session_id++;
    }

    void RetireSession_(Sessions::iterator it) {
        const Session& session = it->second;

        Record record;
            record.name = session.UserName;
            record.score = session.player.score;
            record.play_time_sec = session.player.play_time_ms / 1000.0;
        
        // TODO: ЗАПИСЬ В БД //records_.push_back(record);

        session_tokens_.Remove(session.AuthToken);
        sessions_.erase(it);
    }

    enum class PlayerMovementState { IDLE, MOVED, RETIRED };
    PlayerMovementState UpdatePlayerMovement_(Session& session, std::chrono::milliseconds time_delta_ms) const {
        Player& player = session.player;
        
        // Игрок не перемещается
        const double speed_len = std::hypot(player.speed.x, player.speed.y);
        if (speed_len < MIN_SPEED_EPS) {
            player.play_time_ms += time_delta_ms.count();
            if (player.play_time_ms >= game_.GetDogRetirementTime()) {
                return PlayerMovementState::RETIRED;
            }
            return PlayerMovementState::IDLE;
        }
        player.play_time_ms = 0;

        const Map* map_ptr = game_.FindMap(session.MapId);

        // Игрок не в игре
        if (!map_ptr) return PlayerMovementState::RETIRED;

        const Map& map = *map_ptr;

        const int total_ms = static_cast<int>(time_delta_ms.count());
        const double dt_s = 0.001;  // 1 мс на шаг

        player.prev_position = player.curr_position;

        for (int ms = 0; ms < total_ms; ++ms) {
            if (player.speed.x == 0.0 && player.speed.y == 0.0) break;

            double x = player.curr_position.x;
            double y = player.curr_position.y;

            double dx = player.speed.x * dt_s;
            double dy = player.speed.y * dt_s;

            // Двигаем X
            if (dx != 0.0) {
                double new_x = x + dx;
                if (!map.IsOnRoad(new_x, y)) {
                    if (dx > 0) {
                        double bound = x;
                        for (const auto& er : map.GetExpandedRoads()) {
                            if (x >= er.x_min && x <= er.x_max &&
                                y >= er.y_min && y <= er.y_max) {
                                bound = std::max(bound, er.x_max);
                            }
                        }
                        new_x = bound;
                    } else {
                        double bound = x;
                        for (const auto& er : map.GetExpandedRoads()) {
                            if (x >= er.x_min && x <= er.x_max &&
                                y >= er.y_min && y <= er.y_max) {
                                bound = std::min(bound, er.x_min);
                            }
                        }
                        new_x = bound;
                    }
                    player.speed = {0.0, 0.0};
                }
                x = new_x;
            }

            // Двигаем Y
            if (dy != 0.0) {
                double new_y = y + dy;
                if (!map.IsOnRoad(x, new_y)) {
                    if (dy > 0) {
                        double bound = y;
                        for (const auto& er : map.GetExpandedRoads()) {
                            if (x >= er.x_min && x <= er.x_max &&
                                y >= er.y_min && y <= er.y_max) {
                                bound = std::max(bound, er.y_max);
                            }
                        }
                        new_y = bound;
                    } else {
                        double bound = y;
                        for (const auto& er : map.GetExpandedRoads()) {
                            if (x >= er.x_min && x <= er.x_max &&
                                y >= er.y_min && y <= er.y_max) {
                                bound = std::min(bound, er.y_min);
                            }
                        }
                        new_y = bound;
                    }
                    player.speed = {0.0, 0.0};
                }
                y = new_y;
            }

            player.curr_position.x = x;
            player.curr_position.y = y;
        }

        return PlayerMovementState::MOVED;
    }

    void UpdateLostObjects_(model::Map& map, std::chrono::milliseconds time_delta_ms) {
        const unsigned new_loot_count = game_.GetLootGenerator().Generate(
            time_delta_ms, map.GetLostObjects().size(), map.GetLootersCount());
        if (new_loot_count == 0) return;

        const size_t current_loot_types_count = map.GetLootTypesCount();
        if (current_loot_types_count == 0) return;

        std::mt19937 rnd{std::random_device{}()};
        std::uniform_int_distribution<size_t> type_dist(0, current_loot_types_count - 1);
        for (unsigned i = 0; i < new_loot_count; ++i) {
            const size_t type_index = type_dist(rnd);
            model::Position pos = game_.GetRoadPosition(RANDOM_LOOT_SPAWN, map.GetId());
            map.AddLostObject(type_index, pos);
        }
    }

    void UpdateGatherers_(Map& map, ActiveSessions& map_active_sessions) {
        // Адаптер коллизий
        MapItemGathererProvider provider(map.GetLostObjects(), map_active_sessions);
        TickEvents tick_events;

        // Сбор событий собирателей
        for (size_t gid = 0; gid < provider.GatherersCount(); ++gid) {
            CollectGathererTickEvents_(map, gid, provider, tick_events);
        }

        // Сортировка событий по достижимости за тик 
        std::sort(tick_events.begin(), tick_events.end(), 
            [](const TickEvent& a, const TickEvent& b) {
                return a.proj_ratio < b.proj_ratio;
            }
        );

        // Обработка событий
        ProcessTickEvents_(map, provider, tick_events);
    }

    // Сбор событий одного собирателя
    void CollectGathererTickEvents_(const Map& map, size_t gatherer_id, 
        const MapItemGathererProvider& provider, TickEvents& tick_events) 
    {
        auto gatherer = provider.GetGatherer(gatherer_id);
        if (gatherer.start_pos == gatherer.end_pos) return;

        // Сбор предметов
        for (size_t item_id = 0; item_id < provider.ItemsCount(); ++item_id) {
            auto item = provider.GetItem(item_id);
            auto res = Collect(gatherer.start_pos, gatherer.end_pos, item.position);
            if (res.IsCollected(PLAYER_RADIUS + ITEM_WIDTH * 0.5)) {
                tick_events.push_back(TickEvent{
                    .type = TickEventType::Collect,
                    .proj_ratio = res.proj_ratio,
                    .gatherer_id = gatherer_id,
                    .target_id = item_id
                });
            }
        }

        // Достижение офиса
        const auto& offices = map.GetOffices();
        for (size_t office_id = 0; office_id < offices.size(); ++office_id) {
            const auto& office = offices[office_id];
            geom::Point2D office_pos{
                static_cast<double>(office.GetPosition().x),
                static_cast<double>(office.GetPosition().y)
            };
            auto res = ReachOffice(gatherer.start_pos, gatherer.end_pos, office_pos);
            if (res.IsCollected(PLAYER_RADIUS + OFFICE_RADIUS)) {
                tick_events.push_back(TickEvent{
                    .type = TickEventType::DropAtBase,
                    .proj_ratio = res.proj_ratio,
                    .gatherer_id = gatherer_id,
                    .target_id = office_id
                });
            }
        }
    }

    // Обработка событий
    void ProcessTickEvents_(Map& map, 
        MapItemGathererProvider& provider, const TickEvents& tick_events) 
    {
        std::unordered_set<size_t> grab_items;
        for (const auto& te : tick_events) {
            Session& session = provider.GetGathererSession(te.gatherer_id);
            Bag& bag = session.player.bag;

            // Сбор в рюкзак
            if (te.type == TickEventType::Collect) {
                // если предмет уже подобран в этом тике
                if (grab_items.count(te.target_id)) continue; 
                
                const auto& lo = provider.GetLostObject(te.target_id);
                if (bag.size() >= map.GetBagCapacity()) continue; // рюкзак полон
                
                bag.push_back(lo); // забираем в рюкзак копию
                map.RemoveLostObjectById(lo.id); // удаление с карты
                grab_items.insert(lo.id); // отмечаем что забрали в этом тике
                continue;
            }

            // Сброс предметов на базе и начисление очков
            if (te.type == TickEventType::DropAtBase) {
                const app::game::MapExtraData& med = game_.GetMapExtraData(map);
                for (const auto& lo : bag) {
                    const LootType& lt = med[lo.type];
                    session.player.score += lt.value;
                }
                bag.clear();
                continue;
            }
        }
    }

};

} // namespace app
