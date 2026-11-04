#pragma once

#include <pqxx/connection>
#include <pqxx/transaction>

namespace repo {

class Database {
public:
    explicit Database(pqxx::connection connection);

    // AuthorRepositoryImpl& GetAuthors() & { return authors_; }
    // BookRepositoryImpl& GetBooks() & { return books_; }

private:
    pqxx::connection connection_;
    // AuthorRepositoryImpl authors_{connection_};
    // BookRepositoryImpl books_{connection_};
};

} // namespace repo