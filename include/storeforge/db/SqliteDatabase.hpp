#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

namespace storeforge::db {

class SqliteStatement {
public:
    SqliteStatement(sqlite3* db, const std::string& sql);
    ~SqliteStatement();

    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;

    SqliteStatement(SqliteStatement&& other) noexcept;
    SqliteStatement& operator=(SqliteStatement&& other) noexcept;

    void bindInt(int index, int value);
    void bindInt64(int index, int64_t value);
    void bindDouble(int index, double value);
    void bindText(int index, const std::string& value);
    void bindNull(int index);

    bool step();
    void reset();

    [[nodiscard]] bool isNull(int column) const;
    [[nodiscard]] int columnInt(int column) const;
    [[nodiscard]] int64_t columnInt64(int column) const;
    [[nodiscard]] double columnDouble(int column) const;
    [[nodiscard]] std::string columnText(int column) const;

private:
    sqlite3* db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
};

class SqliteDatabase {
public:
    explicit SqliteDatabase(const std::string& path);
    ~SqliteDatabase();

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    void exec(const std::string& sql);
    [[nodiscard]] SqliteStatement prepare(const std::string& sql) const;

    void begin();
    void commit();
    void rollback() noexcept;

    [[nodiscard]] int64_t lastInsertRowId() const;
    [[nodiscard]] int changes() const;
    [[nodiscard]] std::recursive_mutex& mutex() const noexcept { return mutex_; }

private:
    sqlite3* db_ = nullptr;
    mutable std::recursive_mutex mutex_;
};

} // namespace storeforge::db
