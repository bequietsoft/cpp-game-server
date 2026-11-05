#include "repo.h"

#include <pqxx/zview.hxx>
#include <pqxx/transaction.hxx>
#include <pqxx/result>

#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <boost/uuid/uuid_generators.hpp>

#include <stdexcept>
#include <string>

namespace repo {

using namespace std::literals;
using pqxx::operator""_zv;

Database::Database(const std::string& db_url, size_t capacity)
    : pool_{capacity, [db_url] {
        auto conn = std::make_shared<pqxx::connection>(db_url);

        // Схема достаточно создать один раз — но безопасно и в фабрике каждого соединения
        pqxx::work work{*conn};
        work.exec(R"(
            CREATE TABLE IF NOT EXISTS retired_players (
                id UUID CONSTRAINT retired_players_id_pk PRIMARY KEY,
                name VARCHAR(100) NOT NULL CHECK (name <> ''),
                score INT NOT NULL DEFAULT 0,
                play_time_ms BIGINT NOT NULL DEFAULT 0
            );

            CREATE INDEX IF NOT EXISTS retired_players_order_idx
                ON retired_players (score DESC, play_time_ms ASC, name ASC);
        )"_zv);
        work.commit();

        conn->prepare(
            "save_record",
            "INSERT INTO retired_players (id, name, score, play_time_ms) "
            "VALUES ($1, $2, $3, $4)");

        conn->prepare(
            "get_records",
            "SELECT name, score, play_time_ms FROM retired_players "
            "ORDER BY score DESC, play_time_ms ASC, name ASC "
            "OFFSET $1 LIMIT $2");

        return conn;
    }} {}

void Database::SaveRecord(const Record& record) {
    static boost::uuids::random_generator uuid_gen;

    auto connection = pool_.GetConnection();
    pqxx::work work{*connection};

    work.exec_prepared(
        "save_record",
        boost::uuids::to_string(uuid_gen()), 
        record.name, record.score, record.play_time_ms
    );

    work.commit();
    // connection вернётся в пул в деструкторе ConnectionPool::ConnectionWrapper 
}

std::vector<Record> Database::GetRecords(size_t offset, size_t limit) {
    auto connection = pool_.GetConnection();

    pqxx::read_transaction work{*connection};
    auto rows = work.exec_prepared(
        "get_records", 
        offset, limit
    );

    std::vector<Record> result;
    result.reserve(rows.size());

    for (const auto& row : rows) {
        Record record;
            record.name = std::move(row[0].as<std::string>());
            record.score = row[1].as<int>();
            record.play_time_ms = row[2].as<long>();
        result.push_back(std::move(record));
    }
    return result;
}

}  // namespace repo
