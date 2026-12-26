#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct sqlite3;

namespace torrent {

class DatabaseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Keeps the torrents and settings between runs, in one SQLite file. Every change is on its own
// complete when the function returns. Functions throw DatabaseError.
class Database {
public:
    // Opens or creates the file. The path is UTF-8.
    explicit Database(const std::string& path);

    // In the order they were added.
    [[nodiscard]] std::vector<std::pair<std::string, std::vector<char>>> torrents() const;
    void store_torrent(const std::string& id, const std::vector<char>& data);
    void remove_torrent(const std::string& id);

    // Text with the rules of one torrent, empty if it has none.
    [[nodiscard]] std::string rules(const std::string& id) const;
    // Does nothing if the torrent is not stored.
    void store_rules(const std::string& id, const std::string& rules);

    // The text stored under this name, or an empty text.
    [[nodiscard]] std::string setting(const std::string& name) const;
    void store_setting(const std::string& name, const std::string& value);

private:
    struct Close {
        void operator()(sqlite3* database) const;
    };

    void run(const std::string& sql) const;
    void migrate();

    std::unique_ptr<sqlite3, Close> database_;
};

} // namespace torrent
