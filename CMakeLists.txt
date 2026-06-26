cmake_minimum_required(VERSION 3.20)
project(upi_mesh_cpp)

set(CMAKE_CXX_STANDARD 17)

find_package(OpenSSL REQUIRED)

add_executable(upi_mesh
    vendor/sqlite3.c
    src/crypto/ServerKeyHolder.cpp
    src/crypto/HybridCryptoService.cpp
    src/model/Database.cpp
    src/service/IdempotencyService.cpp
    src/service/SettlementService.cpp
    src/service/BridgeIngestionService.cpp
    src/service/VirtualDevice.cpp
    src/service/MeshSimulatorService.cpp
    src/controller/ApiController.cpp
    src/main.cpp
)

target_include_directories(upi_mesh PRIVATE vendor src)
target_link_libraries(upi_mesh OpenSSL::SSL OpenSSL::Crypto ws2_32 crypt32)

add_executable(upi_mesh_test
    vendor/sqlite3.c
    src/crypto/ServerKeyHolder.cpp
    src/crypto/HybridCryptoService.cpp
    src/model/Database.cpp
    src/service/IdempotencyService.cpp
    src/service/SettlementService.cpp
    src/service/BridgeIngestionService.cpp
    src/test_concurrency.cpp
)
target_include_directories(upi_mesh_test PRIVATE vendor src)
target_link_libraries(upi_mesh_test OpenSSL::SSL OpenSSL::Crypto ws2_32 crypt32)
