#include "storeforge/db/SqliteDatabase.hpp"
#include "storeforge/core/Exceptions.hpp"

#if defined(STOREFORGE_HAS_SQLITE)
#include <sqlite3.h>
#endif

namespace storeforge::db {

#if defined(STOREFORGE_HAS_SQLITE)

SqliteStatement::SqliteStatement(sqlite3* db, const std::string& sql)
    : db_(db) {
    if (sqlite3_prepare_v2(db_, sql.c_str(), static_cast<int>(sql.size()), &stmt_, nullptr) != SQLITE_OK) {
        std::string err = db_ ? sqlite3_errmsg(db_) : "Unknown SQLite error";
        throw core::DatabaseException("SQLite prepare failed: " + err);
    }
}

SqliteStatement::~SqliteStatement() {
    if (stmt_) {
        sqlite3_finalize(stmt_);
        stmt_ = nullptr;
    }
}

SqliteStatement::SqliteStatement(SqliteStatement&& other) noexcept
    : db_(other.db_), stmt_(other.stmt_) {
    other.db_ = nullptr;
    other.stmt_ = nullptr;
}

SqliteStatement& SqliteStatement::operator=(SqliteStatement&& other) noexcept {
    if (this != &other) {
        if (stmt_) {
            sqlite3_finalize(stmt_);
        }
        db_ = other.db_;
        stmt_ = other.stmt_;
        other.db_ = nullptr;
        other.stmt_ = nullptr;
    }
    return *this;
}

void SqliteStatement::bindInt(int index, int value) {
    if (sqlite3_bind_int(stmt_, index, value) != SQLITE_OK) {
        throw core::DatabaseException(std::string("SQLite bindInt failed: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bindInt64(int index, int64_t value) {
    if (sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value)) != SQLITE_OK) {
        throw core::DatabaseException(std::string("SQLite bindInt64 failed: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bindDouble(int index, double value) {
    if (sqlite3_bind_double(stmt_, index, value) != SQLITE_OK) {
        throw core::DatabaseException(std::string("SQLite bindDouble failed: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bindText(int index, const std::string& value) {
    if (sqlite3_bind_text(stmt_, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT) != SQLITE_OK) {
        throw core::DatabaseException(std::string("SQLite bindText failed: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bindNull(int index) {
    if (sqlite3_bind_null(stmt_, index) != SQLITE_OK) {
        throw core::DatabaseException(std::string("SQLite bindNull failed: ") + sqlite3_errmsg(db_));
    }
}

bool SqliteStatement::step() {
    int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    throw core::DatabaseException(std::string("SQLite step failed: ") + sqlite3_errmsg(db_));
}

void SqliteStatement::reset() {
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

bool SqliteStatement::isNull(int column) const {
    return sqlite3_column_type(stmt_, column) == SQLITE_NULL;
}

int SqliteStatement::columnInt(int column) const {
    return sqlite3_column_int(stmt_, column);
}

int64_t SqliteStatement::columnInt64(int column) const {
    return static_cast<int64_t>(sqlite3_column_int64(stmt_, column));
}

double SqliteStatement::columnDouble(int column) const {
    return sqlite3_column_double(stmt_, column);
}

std::string SqliteStatement::columnText(int column) const {
    const unsigned char* text = sqlite3_column_text(stmt_, column);
    if (!text) {
        return "";
    }
    int bytes = sqlite3_column_bytes(stmt_, column);
    return std::string(reinterpret_cast<const char*>(text), static_cast<size_t>(bytes));
}

SqliteDatabase::SqliteDatabase(const std::string& path) {
    if (sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK) {
        std::string err = db_ ? sqlite3_errmsg(db_) : "Unable to allocate sqlite3 handle";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw core::DatabaseException("Failed to open SQLite database '" + path + "': " + err);
    }

    sqlite3_busy_timeout(db_, 5000);
    exec("PRAGMA foreign_keys = ON;");
    exec("PRAGMA journal_mode = WAL;");
}

SqliteDatabase::~SqliteDatabase() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void SqliteDatabase::exec(const std::string& sql) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string err = errMsg ? errMsg : sqlite3_errmsg(db_);
        if (errMsg) {
            sqlite3_free(errMsg);
        }
        throw core::DatabaseException("SQLite exec failed: " + err);
    }
}

SqliteStatement SqliteDatabase::prepare(const std::string& sql) const {
    return SqliteStatement(db_, sql);
}

void SqliteDatabase::begin() {
    exec("BEGIN IMMEDIATE;");
}

void SqliteDatabase::commit() {
    exec("COMMIT;");
}

void SqliteDatabase::rollback() noexcept {
    try {
        exec("ROLLBACK;");
    } catch (...) {
    }
}

int64_t SqliteDatabase::lastInsertRowId() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return static_cast<int64_t>(sqlite3_last_insert_rowid(db_));
}

int SqliteDatabase::changes() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return sqlite3_changes(db_);
}

#else

SqliteStatement::SqliteStatement(sqlite3*, const std::string&) {
    throw core::DatabaseException("SQLite3 support disabled in build");
}
SqliteStatement::~SqliteStatement() = default;
SqliteStatement::SqliteStatement(SqliteStatement&&) noexcept = default;
SqliteStatement& SqliteStatement::operator=(SqliteStatement&&) noexcept = default;
void SqliteStatement::bindInt(int, int) {}
void SqliteStatement::bindInt64(int, int64_t) {}
void SqliteStatement::bindDouble(int, double) {}
void SqliteStatement::bindText(int, const std::string&) {}
void SqliteStatement::bindNull(int) {}
bool SqliteStatement::step() { return false; }
void SqliteStatement::reset() {}
bool SqliteStatement::isNull(int) const { return true; }
int SqliteStatement::columnInt(int) const { return 0; }
int64_t SqliteStatement::columnInt64(int) const { return 0; }
double SqliteStatement::columnDouble(int) const { return 0.0; }
std::string SqliteStatement::columnText(int) const { return ""; }

SqliteDatabase::SqliteDatabase(const std::string&) {
    throw core::DatabaseException("SQLite3 support disabled in build");
}
SqliteDatabase::~SqliteDatabase() = default;
void SqliteDatabase::exec(const std::string&) {}
SqliteStatement SqliteDatabase::prepare(const std::string& sql) const { return SqliteStatement(nullptr, sql); }
void SqliteDatabase::begin() {}
void SqliteDatabase::commit() {}
void SqliteDatabase::rollback() noexcept {}
int64_t SqliteDatabase::lastInsertRowId() const { return 0; }
int SqliteDatabase::changes() const { return 0; }

#endif

} // namespace storeforge::db
