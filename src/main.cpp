#include "httplib.h"
#include "crypto/ServerKeyHolder.h"
#include "crypto/HybridCryptoService.h"
#include "model/Database.h"
#include "service/IdempotencyService.h"
#include "service/SettlementService.h"
#include "service/BridgeIngestionService.h"
#include "service/MeshSimulatorService.h"
#include "controller/ApiController.h"
#include <iostream>
#include <fstream>
#include <sstream>

int main() {
    std::cout << "Starting UPI Mesh C++ Server...\n";

    Database         db;
    ServerKeyHolder  keys;
    HybridCryptoService crypto(keys);
    IdempotencyService  idempotency;
    SettlementService   settlement(db);
    BridgeIngestionService bridge(idempotency, settlement, crypto);
    MeshSimulatorService   mesh(bridge, crypto);

    ApiController controller(db, keys, crypto, idempotency, settlement, bridge, mesh);

    httplib::Server svr;

    // Serve dashboard HTML
    svr.Get("/", [](const httplib::Request&, httplib::Response& res) {
        std::ifstream f("dashboard.html");
        if (!f.is_open()) {
            res.set_content("dashboard.html not found", "text/plain");
            return;
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        res.set_content(ss.str(), "text/html");
    });

    controller.registerRoutes(svr);

    std::cout << "Server running at http://localhost:8080\n";
    svr.listen("0.0.0.0", 8080);
    return 0;
}
