#pragma once
#include "service/MeshSimulatorService.h"
#include "service/BridgeIngestionService.h"
#include "service/IdempotencyService.h"
#include "model/Database.h"
#include "crypto/ServerKeyHolder.h"
#include "crypto/HybridCryptoService.h"
#include "httplib.h"

class ApiController {
public:
    ApiController(Database& db, ServerKeyHolder& keys,
                  HybridCryptoService& crypto, IdempotencyService& idempotency,
                  SettlementService& settlement, BridgeIngestionService& bridge,
                  MeshSimulatorService& mesh);
    void registerRoutes(httplib::Server& svr);
private:
    Database& db_;
    ServerKeyHolder& keys_;
    HybridCryptoService& crypto_;
    IdempotencyService& idempotency_;
    SettlementService& settlement_;
    BridgeIngestionService& bridge_;
    MeshSimulatorService& mesh_;
};
