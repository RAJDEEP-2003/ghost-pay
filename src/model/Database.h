#pragma once
#include <sqlite3.h>
#include <string>
#include <vector>
#include <stdexcept>

struct Account {
    std::string id;
    std::string name;
    double balance;
    int version;
};

struct Transaction {
    int id;
    std::string packetHash;
    std::string sender;
    std::string receiver;
    double amount;
    long long settledAt;
};

class Database {
public:
    Database();
    ~Database();

    void seedAccounts();
    std::vector<Account> getAllAccounts();
    Account getAccount(const std::string& id);
    bool debitCredit(const std::string& sender, const std::string& receiver,
                     double amount, const std::string& packetHash, int& txnId);
    std::vector<Transaction> getRecentTransactions(int limit = 20);
    bool packetAlreadySettled(const std::string& packetHash);

private:
    sqlite3* db_;
    void exec(const std::string& sql);
};
