#include "Database.h"
#include <stdexcept>
#include <cstring>
#include <ctime>

Database::Database() {
    if (sqlite3_open(":memory:", &db_) != SQLITE_OK)
        throw std::runtime_error("Failed to open SQLite DB");

    exec(R"(
        CREATE TABLE IF NOT EXISTS accounts (
            id TEXT PRIMARY KEY,
            name TEXT NOT NULL,
            balance REAL NOT NULL,
            version INTEGER NOT NULL DEFAULT 0
        );
    )");

    exec(R"(
        CREATE TABLE IF NOT EXISTS transactions (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            packet_hash TEXT NOT NULL UNIQUE,
            sender TEXT NOT NULL,
            receiver TEXT NOT NULL,
            amount REAL NOT NULL,
            settled_at INTEGER NOT NULL
        );
    )");

    seedAccounts();
}

Database::~Database() {
    sqlite3_close(db_);
}

void Database::exec(const std::string& sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg(err);
        sqlite3_free(err);
        throw std::runtime_error("SQL error: " + msg);
    }
}

void Database::seedAccounts() {
    exec(R"(
        INSERT OR IGNORE INTO accounts (id, name, balance, version) VALUES
        ('alice', 'Alice', 10000.0, 0),
        ('bob',   'Bob',    5000.0, 0),
        ('carol', 'Carol',  7500.0, 0),
        ('dave',  'Dave',   3000.0, 0);
    )");
}

std::vector<Account> Database::getAllAccounts() {
    std::vector<Account> result;
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(db_, "SELECT id, name, balance, version FROM accounts;", -1, &stmt, nullptr);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Account a;
        a.id      = (const char*)sqlite3_column_text(stmt, 0);
        a.name    = (const char*)sqlite3_column_text(stmt, 1);
        a.balance = sqlite3_column_double(stmt, 2);
        a.version = sqlite3_column_int(stmt, 3);
        result.push_back(a);
    }
    sqlite3_finalize(stmt);
    return result;
}

Account Database::getAccount(const std::string& id) {
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(db_, "SELECT id, name, balance, version FROM accounts WHERE id=?;", -1, &stmt, nullptr);
    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_STATIC);
    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        throw std::runtime_error("Account not found: " + id);
    }
    Account a;
    a.id      = (const char*)sqlite3_column_text(stmt, 0);
    a.name    = (const char*)sqlite3_column_text(stmt, 1);
    a.balance = sqlite3_column_double(stmt, 2);
    a.version = sqlite3_column_int(stmt, 3);
    sqlite3_finalize(stmt);
    return a;
}

bool Database::debitCredit(const std::string& sender, const std::string& receiver,
                            double amount, const std::string& packetHash, int& txnId) {
    exec("BEGIN IMMEDIATE;");
    try {
        Account s = getAccount(sender);
        if (s.balance < amount) {
            exec("ROLLBACK;");
            return false;
        }

        // debit sender with optimistic lock
        sqlite3_stmt* stmt;
        sqlite3_prepare_v2(db_,
            "UPDATE accounts SET balance=balance-?, version=version+1 WHERE id=? AND version=?;",
            -1, &stmt, nullptr);
        sqlite3_bind_double(stmt, 1, amount);
        sqlite3_bind_text(stmt, 2, sender.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 3, s.version);
        sqlite3_step(stmt);
        int changed = sqlite3_changes(db_);
        sqlite3_finalize(stmt);
        if (changed == 0) { exec("ROLLBACK;"); return false; }

        // credit receiver
        sqlite3_prepare_v2(db_,
            "UPDATE accounts SET balance=balance+?, version=version+1 WHERE id=?;",
            -1, &stmt, nullptr);
        sqlite3_bind_double(stmt, 1, amount);
        sqlite3_bind_text(stmt, 2, receiver.c_str(), -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);

        // write ledger
        long long now = (long long)time(nullptr) * 1000;
        sqlite3_prepare_v2(db_,
            "INSERT INTO transactions (packet_hash, sender, receiver, amount, settled_at) VALUES (?,?,?,?,?);",
            -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, packetHash.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, sender.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, receiver.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_double(stmt, 4, amount);
        sqlite3_bind_int64(stmt, 5, now);
        sqlite3_step(stmt);
        txnId = (int)sqlite3_last_insert_rowid(db_);
        sqlite3_finalize(stmt);

        exec("COMMIT;");
        return true;
    } catch (...) {
        exec("ROLLBACK;");
        throw;
    }
}

std::vector<Transaction> Database::getRecentTransactions(int limit) {
    std::vector<Transaction> result;
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(db_,
        "SELECT id, packet_hash, sender, receiver, amount, settled_at FROM transactions ORDER BY id DESC LIMIT ?;",
        -1, &stmt, nullptr);
    sqlite3_bind_int(stmt, 1, limit);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Transaction t;
        t.id         = sqlite3_column_int(stmt, 0);
        t.packetHash = (const char*)sqlite3_column_text(stmt, 1);
        t.sender     = (const char*)sqlite3_column_text(stmt, 2);
        t.receiver   = (const char*)sqlite3_column_text(stmt, 3);
        t.amount     = sqlite3_column_double(stmt, 4);
        t.settledAt  = sqlite3_column_int64(stmt, 5);
        result.push_back(t);
    }
    sqlite3_finalize(stmt);
    return result;
}

bool Database::packetAlreadySettled(const std::string& packetHash) {
    sqlite3_stmt* stmt;
    sqlite3_prepare_v2(db_,
        "SELECT COUNT(*) FROM transactions WHERE packet_hash=?;",
        -1, &stmt, nullptr);
    sqlite3_bind_text(stmt, 1, packetHash.c_str(), -1, SQLITE_STATIC);
    sqlite3_step(stmt);
    int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count > 0;
}
