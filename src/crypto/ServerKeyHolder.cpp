#include "ServerKeyHolder.h"
#include <openssl/rsa.h>
#include <openssl/evp.h>
#include <openssl/bio.h>
#include <openssl/pem.h>
#include <stdexcept>
#include <vector>

ServerKeyHolder::ServerKeyHolder() {
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
    EVP_PKEY_keygen_init(ctx);
    EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, 2048);
    pkey_ = nullptr;
    if (EVP_PKEY_keygen(ctx, &pkey_) <= 0)
        throw std::runtime_error("RSA keygen failed");
    EVP_PKEY_CTX_free(ctx);
}

ServerKeyHolder::~ServerKeyHolder() {
    EVP_PKEY_free(pkey_);
}

EVP_PKEY* ServerKeyHolder::getPrivateKey() const { return pkey_; }
EVP_PKEY* ServerKeyHolder::getPublicKey() const { return pkey_; }

std::string ServerKeyHolder::getPublicKeyBase64() const {
    BIO* bio = BIO_new(BIO_s_mem());
    PEM_write_bio_PUBKEY(bio, pkey_);
    char* data;
    long len = BIO_get_mem_data(bio, &data);
    std::string result(data, len);
    BIO_free(bio);
    return result;
}
