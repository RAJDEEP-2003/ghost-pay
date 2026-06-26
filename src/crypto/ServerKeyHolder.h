#pragma once
#include <openssl/rsa.h>
#include <openssl/evp.h>
#include <string>

class ServerKeyHolder {
public:
    ServerKeyHolder();
    ~ServerKeyHolder();
    EVP_PKEY* getPrivateKey() const;
    EVP_PKEY* getPublicKey() const;
    std::string getPublicKeyBase64() const;
private:
    EVP_PKEY* pkey_;
};
