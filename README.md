# GhostPay — Offline Mesh Payment Engine in C++

> Payments that travel invisibly through strangers' phones. Zero internet. Zero trust. Settles exactly once.

You're underground at a concert with no signal. You want to split the bill. Normal UPI fails immediately.

GhostPay solves it: your phone encrypts the payment and passes it to nearby phones via Bluetooth mesh. Those phones carry it hop-by-hop — through strangers who can't read it or tamper with it — until one phone walks outside, gets 4G, and uploads it to the backend. The backend decrypts, verifies, and settles. Exactly once, even if 10 phones upload the same packet simultaneously.

This is a ground-up C++ implementation. No Spring Boot. No frameworks. Every layer — crypto, HTTP, database, concurrency — written manually.

---

## Demo

![Demo](ghost-pay-demo.gif)

**The flow:**
1. Alice sends ₹500 to Bob — packet encrypted, injected into mesh
2. Gossip rounds — all 5 phones now carry the same packet
3. Bridge phone walks outside — uploads to backend
4. Alice: ₹10,000 → ₹9,500 | Bob: ₹5,000 → ₹5,500
5. Transaction ledger: **SETTLED**

---

## The Three Hard Problems

### 1. Untrusted Strangers Carry Your Money

A random person's phone holds your encrypted transaction. They must not be able to read it or tamper with it.

**Solution: Hybrid RSA-OAEP + AES-256-GCM encryption.**

- Fresh AES-256 key generated per packet
- Payload encrypted with AES-256-GCM (fast + authenticated)
- AES key encrypted with server's RSA-2048 public key (OAEP padding)
- If anyone flips a single bit anywhere in the packet, the GCM authentication tag fails and the server rejects it before touching the ledger

This is the same hybrid scheme TLS uses internally.

### 2. The Duplicate Storm

Five phones all carry the same packet. They all get internet at the same moment. All five POST to the backend simultaneously. Naive processing = Alice debited 5 times.

**Solution: Atomic compare-and-set on the ciphertext hash.**

```
SHA-256(ciphertext) → claim in std::unordered_map protected by std::mutex
First thread to claim: proceeds to decrypt and settle
Every other thread: DUPLICATE_DROPPED before any work is done
```

Proven by a concurrency test: 3 threads fire simultaneously at the same packet.
Result: exactly 1 SETTLED, 2 DUPLICATE_DROPPED, Alice debited exactly once.

### 3. Replay Attacks

An attacker captures a valid encrypted packet and replays it days later.

**Solution: Two layers inside the encrypted payload.**
- `signedAt` timestamp — packets older than 24 hours rejected
- `nonce` UUID — every payment has a unique nonce, so the idempotency cache catches exact replays permanently

---

## Architecture

```
SENDER PHONE (offline)
  PaymentInstruction { sender, receiver, amount, nonce, signedAt }
         │
         ▼  RSA-OAEP wraps AES key + AES-256-GCM encrypts payload
  MeshPacket { packetId, ttl, ciphertext }
         │
         │  Bluetooth gossip — TTL decrements per hop
         ▼
  phone-alice → phone-stranger1 → phone-stranger2 → phone-bridge
                                                          │
                                                          │  walks outside, gets 4G
                                                          ▼  HTTP POST
                                                    C++ BACKEND
                                                          │
                                              [1] SHA-256(ciphertext)
                                                          │
                                              [2] Atomic claim (std::mutex)
                                                  duplicate? → DROP
                                                          │
                                              [3] RSA-OAEP decrypt AES key
                                                          │
                                              [4] AES-256-GCM decrypt payload
                                                  tampered? → INVALID
                                                          │
                                              [5] Freshness check (signedAt < 24h)
                                                          │
                                              [6] SQLite BEGIN IMMEDIATE
                                                  debit sender + credit receiver
                                                  write ledger row
                                                  COMMIT → SETTLED
```

---

## Why C++ Instead of Java

The original concept exists as a Java/Spring Boot demo. This is a full reimplementation in C++ to demonstrate systems-level understanding:

| Java/Spring Boot | GhostPay C++ |
|---|---|
| Spring Boot handles HTTP routing | cpp-httplib — every route registered manually |
| JPA/Hibernate handles SQL | SQLite3 — every query written by hand |
| Java standard crypto library | OpenSSL EVP API directly |
| `ConcurrentHashMap` (built-in thread safe) | `std::unordered_map` + `std::mutex` |
| `@Transactional` annotation | SQLite `BEGIN IMMEDIATE` + manual ROLLBACK |
| `@Version` optimistic lock | `version` column + `UPDATE WHERE version=?` |
| Maven | CMake |
| ~300 lines of application logic | ~800 lines — every layer explicit |

---

## Tech Stack

- **Language:** C++17
- **Crypto:** OpenSSL 3.x — RSA-OAEP, AES-256-GCM, SHA-256
- **Database:** SQLite3 amalgamation — in-memory, atomically transacted
- **HTTP Server:** cpp-httplib (single header, zero dependencies)
- **JSON:** nlohmann/json (single header)
- **Build:** CMake 4.x + MinGW-w64 GCC 16
- **Concurrency:** `std::thread`, `std::mutex`, `std::atomic`

---

## Project Structure

```
ghost-pay/
├── CMakeLists.txt
├── dashboard.html               Live demo UI (dark theme)
├── vendor/
│   ├── httplib.h                HTTP server (single header)
│   ├── json.hpp                 JSON (single header)
│   ├── sqlite3.h / sqlite3.c    SQLite amalgamation
└── src/
    ├── main.cpp                 Server entry point
    ├── crypto/
    │   ├── ServerKeyHolder      RSA-2048 keypair generation
    │   └── HybridCryptoService  RSA-OAEP + AES-256-GCM + SHA-256
    ├── model/
    │   └── Database             SQLite — accounts, transactions, optimistic lock
    ├── service/
    │   ├── IdempotencyService   std::mutex + unordered_map claim
    │   ├── SettlementService    Atomic debit + credit + ledger
    │   ├── BridgeIngestionService  THE pipeline: hash→claim→decrypt→freshness→settle
    │   ├── VirtualDevice        One simulated phone in the mesh
    │   └── MeshSimulatorService Gossip protocol across 5 virtual devices
    ├── controller/
    │   └── ApiController        All 9 REST endpoints
    └── test_concurrency.cpp     3-thread idempotency test + tamper test
```

---

## How to Run

### Prerequisites
- MSYS2 UCRT64 with GCC 16+
- OpenSSL 3.x (`pacman -S mingw-w64-ucrt-x86_64-openssl`)
- CMake 3.20+ (`pacman -S mingw-w64-ucrt-x86_64-cmake`)

### Build
```bash
git clone https://github.com/RAJDEEP-2003/ghost-pay.git
cd ghost-pay
mkdir build && cd build
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
mingw32-make -j4
```

### Run
```bash
cd ..
./build/upi_mesh.exe
```

Open `http://localhost:8080`

### Run Tests
```bash
./build/upi_mesh_test.exe
```

Expected output:
```
=== UPI Mesh C++ Test Suite ===
[TEST 1] Encrypt/Decrypt round trip:        PASS
[TEST 2] Tampered ciphertext rejected:      PASS
[TEST 3] 3 bridges simultaneous settlement: PASS (settled=1 duplicates=2 invalid=0)
[TEST 3] Alice debited exactly once:        PASS (balance=9500)
=== Tests complete ===
```

---

## API Reference

| Method | Path | What it does |
|---|---|---|
| GET | `/` | Dashboard HTML |
| GET | `/api/server-key` | Server RSA public key |
| GET | `/api/accounts` | All accounts and balances |
| GET | `/api/transactions` | Last 20 settled transactions |
| GET | `/api/mesh/state` | State of all 5 virtual devices |
| POST | `/api/demo/send` | Encrypt + inject packet into mesh |
| POST | `/api/mesh/gossip` | Run one gossip round |
| POST | `/api/mesh/flush` | Bridge uploads to backend |
| POST | `/api/mesh/reset` | Clear mesh + idempotency cache |
| POST | `/api/bridge/ingest` | The production ingest endpoint |

### `/api/bridge/ingest` response
```json
{
  "outcome": "SETTLED",
  "packetHash": "a3f8c9...",
  "transactionId": 1,
  "reason": null
}
```
Possible outcomes: `SETTLED`, `DUPLICATE_DROPPED`, `INVALID`

---

## What's NOT Real (Honest Limitations)

| What's in this demo | What production needs |
|---|---|
| Software-simulated mesh | Real BLE GATT or Wi-Fi Direct |
| In-memory SQLite | PostgreSQL with replicas |
| `std::unordered_map` idempotency | Redis `SET NX EX` |
| RSA keypair regenerated on startup | Private key in HSM (AWS KMS) |
| No auth on bridge endpoint | Mutual TLS + signed bridge certificates |
| Server-side packet creation | Same crypto on Android (Kotlin port) |
| No rate limiting | Per-bridge velocity checks |

The cryptography and idempotency logic is production-shaped. The infrastructure around it is what changes.

---

## Honest Concept Limitations

These are not bugs — they're inherent to "no internet anywhere in the chain":

1. **Receiver can't verify funds offline.** When Alice shows Bob "₹500 sent," it's an IOU until the packet settles. If Alice has no funds when it reaches the backend, it rejects. This is why real offline UPI (UPI Lite) uses a pre-funded hardware wallet.
2. **Double-spend is possible offline.** Alice could send ₹500 to Bob in basement A, then ₹500 to Carol in basement B. Whichever packet hits the backend first wins. Same root cause as #1.
3. **Bluetooth is hard in real life.** Background BLE on Android is heavily throttled. iOS peripheral mode is locked down. This demo skips that entirely by simulating the mesh in software.

The honest name for this concept is **mesh-routed deferred settlement** — not real-time offline UPI.

---


## Author
**Rajdeep Das**
[GitHub](https://github.com/RAJDEEP-2003) · [Portfolio](https://rajd.netlify.app)
