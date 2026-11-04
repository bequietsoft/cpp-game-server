#include "repo.h"
// #include "../app/game/score.h" // DBG

#include <pqxx/zview.hxx>
#include <pqxx/transaction.hxx>
#include <pqxx/result>

// #include <string>
// #include <vector>
// #include <iostream> // DBG

namespace repo {

using namespace std::literals;
using pqxx::operator"" _zv;

Database::Database(pqxx::connection connection)
    : connection_{std::move(connection)} {
    pqxx::work work{connection_};
    
    work.exec(R"(
        CREATE TABLE IF NOT EXISTS retired_players (
            id UUID CONSTRAINT retired_player_id_constraint PRIMARY KEY,
            name VARCHAR(100) NOT NULL,
            CONSTRAINT name_unique UNIQUE (name),
            CONSTRAINT name_not_empty CHECK (name <> ''),
            score INT NOT NULL,
            playTime INT
        );
        
        CREATE INDEX IF NOT EXISTS retired_players_order_idx
            ON retired_players (score DESC, play_time_ms ASC, name ASC);
    )"_zv);

    work.commit();
}

} // namespace repo