#include "service/database.h"

#include <sqlite3.h>

#include <array>

namespace torrent {

namespace {

// Each entry brings the file from the version of its position to the next one. Only add to the
// end, because files with the earlier versions exist.
constexpr std::array migrations{
    "CREATE TABLE torrents (position INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, "
    "data BLOB NOT NULL);"
    "CREATE TABLE settings (name TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;",
    "ALTER TABLE torrents ADD COLUMN rules TEXT NOT NULL DEFAULT '';",
};

[[noreturn]] void fail(sqlite3* database) {
    throw DatabaseError(std::string("The database could not be used: ") +
                        (database != nullptr ? sqlite3_errmsg(database) : "out of memory"));
}

class Statement {
public:
    Statement(sqlite3* database, const char* sql) : database_(database) {
        if (sqlite3_prepare_v2(database, sql, -1, &statement_, nullptr) != SQLITE_OK) {
            fail(database);
        }
    }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    // The values have to outlive the statement.
    Statement& bind(int position, const std::string& text) {
        return check(sqlite3_bind_text64(statement_, position, text.data(), text.size(),
                                         SQLITE_STATIC, SQLITE_UTF8));
    }
    Statement& bind(int position, const std::vector<char>& data) {
        return check(
            sqlite3_bind_blob64(statement_, position, data.data(), data.size(), SQLITE_STATIC));
    }

    // Whether there is a row to read.
    bool step() {
        const int result = sqlite3_step(statement_);
        if (result != SQLITE_ROW && result != SQLITE_DONE) {
            fail(database_);
        }
        return result == SQLITE_ROW;
    }

    [[nodiscard]] std::string text(int column) {
        const std::vector<char> bytes = blob(column);
        return {bytes.begin(), bytes.end()};
    }
    [[nodiscard]] std::vector<char> blob(int column) {
        const auto* const data = static_cast<const char*>(sqlite3_column_blob(statement_, column));
        const int size = sqlite3_column_bytes(statement_, column);
        return data == nullptr ? std::vector<char>() : std::vector<char>(data, data + size);
    }
    [[nodiscard]] int number(int column) { return sqlite3_column_int(statement_, column); }

private:
    Statement& check(int result) {
        if (result != SQLITE_OK) {
            fail(database_);
        }
        return *this;
    }

    sqlite3* database_;
    sqlite3_stmt* statement_ = nullptr;
};

} // namespace

void Database::Close::operator()(sqlite3* database) const {
    sqlite3_close(database);
}

Database::Database(const std::string& path) {
    sqlite3* opened = nullptr;
    const int result = sqlite3_open(path.c_str(), &opened);
    database_.reset(opened);
    if (result != SQLITE_OK) {
        fail(opened);
    }
    sqlite3_busy_timeout(opened, 5000);
    run("PRAGMA journal_mode = WAL");
    migrate();
}

void Database::run(const std::string& sql) const {
    if (sqlite3_exec(database_.get(), sql.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) {
        fail(database_.get());
    }
}

void Database::migrate() {
    int version = 0;
    {
        Statement statement(database_.get(), "PRAGMA user_version");
        if (statement.step()) {
            version = statement.number(0);
        }
    }
    if (version > static_cast<int>(migrations.size())) {
        throw DatabaseError("The database was made by a newer version of this program.");
    }
    for (; version < static_cast<int>(migrations.size()); ++version) {
        // One transaction, so that a crash leaves either the old or the new version. If it fails
        // the connection closes, which undoes it.
        run(std::string("BEGIN;") + migrations.at(static_cast<std::size_t>(version)) +
            "PRAGMA user_version = " + std::to_string(version + 1) + ";COMMIT");
    }
}

std::vector<std::pair<std::string, std::vector<char>>> Database::torrents() const {
    std::vector<std::pair<std::string, std::vector<char>>> result;
    Statement statement(database_.get(), "SELECT id, data FROM torrents ORDER BY position");
    while (statement.step()) {
        result.emplace_back(statement.text(0), statement.blob(1));
    }
    return result;
}

void Database::store_torrent(const std::string& id, const std::vector<char>& data) {
    Statement(database_.get(), "INSERT INTO torrents (id, data) VALUES (?1, ?2) "
                               "ON CONFLICT (id) DO UPDATE SET data = excluded.data")
        .bind(1, id)
        .bind(2, data)
        .step();
}

void Database::remove_torrent(const std::string& id) {
    Statement(database_.get(), "DELETE FROM torrents WHERE id = ?1").bind(1, id).step();
}

std::string Database::rules(const std::string& id) const {
    Statement statement(database_.get(), "SELECT rules FROM torrents WHERE id = ?1");
    return statement.bind(1, id).step() ? statement.text(0) : std::string();
}

void Database::store_rules(const std::string& id, const std::string& rules) {
    Statement(database_.get(), "UPDATE torrents SET rules = ?2 WHERE id = ?1")
        .bind(1, id)
        .bind(2, rules)
        .step();
}

std::string Database::setting(const std::string& name) const {
    Statement statement(database_.get(), "SELECT value FROM settings WHERE name = ?1");
    return statement.bind(1, name).step() ? statement.text(0) : std::string();
}

void Database::store_setting(const std::string& name, const std::string& value) {
    Statement(database_.get(), "INSERT INTO settings (name, value) VALUES (?1, ?2) "
                               "ON CONFLICT (name) DO UPDATE SET value = excluded.value")
        .bind(1, name)
        .bind(2, value)
        .step();
}

} // namespace torrent
