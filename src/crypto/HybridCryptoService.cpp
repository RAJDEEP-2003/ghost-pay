#include "HybridCryptoService.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <stdexcept>
#include <vector>
#include <cstring>
#include <sstream>
#include <iomanip>

HybridCryptoService::HybridCryptoService(const ServerKeyHolder& kh) : keyHolder_(kh) {}

static const std::string B64_CHARS =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string HybridCryptoService::toBase64(const std::vector<unsigned char>& data) {
    std::string ret;
    int i = 0, j = 0;
    unsigned char char3[3], char4[4];
    int len = data.size();
    int idx = 0;
    while (len--) {
        char3[i++] = data[idx++];
        if (i == 3) {
            char4[0] = (char3[0] & 0xfc) >> 2;
            char4[1] = ((char3[0] & 0x03) << 4) + ((char3[1] & 0xf0) >> 4);
            char4[2] = ((char3[1] & 0x0f) << 2) + ((char3[2] & 0xc0) >> 6);
            char4[3] = char3[2] & 0x3f;
            for (i = 0; i < 4; i++) ret += B64_CHARS[char4[i]];
            i = 0;
        }
    }
    if (i) {
        for (j = i; j < 3; j++) char3[j] = '\0';
        char4[0] = (char3[0] & 0xfc) >> 2;
        char4[1] = ((char3[0] & 0x03) << 4) + ((char3[1] & 0xf0) >> 4);
        char4[2] = ((char3[1] & 0x0f) << 2) + ((char3[2] & 0xc0) >> 6);
        for (j = 0; j < i + 1; j++) ret += B64_CHARS[char4[j]];
        while (i++ < 3) ret += '=';
    }
    return ret;
}

std::vector<unsigned char> HybridCryptoService::fromBase64(const std::string& encoded) {
    int len = encoded.size();
    int i = 0, j = 0, in_ = 0;
    unsigned char char3[3], char4[4];
    std::vector<unsigned char> ret;
    while (len-- && encoded[in_] != '=' &&
           (isalnum(encoded[in_]) || encoded[in_] == '+' || encoded[in_] == '/')) {
        char4[i++] = encoded[in_++];
        if (i == 4) {
            for (i = 0; i < 4; i++)
                char4[i] = B64_CHARS.find(char4[i]);
            char3[0] = (char4[0] << 2) + ((char4[1] & 0x30) >> 4);
            char3[1] = ((char4[1] & 0xf) << 4) + ((char4[2] & 0x3c) >> 2);
            char3[2] = ((char4[2] & 0x3) << 6) + char4[3];
            for (i = 0; i < 3; i++) ret.push_back(char3[i]);
            i = 0;
        }
    }
    if (i) {
        for (j = i; j < 4; j++) char4[j] = 0;
        for (j = 0; j < 4; j++)
            char4[j] = B64_CHARS.find(char4[j]);
        char3[0] = (char4[0] << 2) + ((char4[1] & 0x30) >> 4);
        char3[1] = ((char4[1] & 0xf) << 4) + ((char4[2] & 0x3c) >> 2);
        char3[2] = ((char4[2] & 0x3) << 6) + char4[3];
        for (j = 0; j < i - 1; j++) ret.push_back(char3[j]);
    }
    return ret;
}

std::string HybridCryptoService::encrypt(const std::string& plaintext) {
    unsigned char aesKey[32], iv[12];
    RAND_bytes(aesKey, sizeof(aesKey));
    RAND_bytes(iv, sizeof(iv));

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr);
    EVP_EncryptInit_ex(ctx, nullptr, nullptr, aesKey, iv);
    std::vector<unsigned char> ciphertext(plaintext.size() + 16);
    int len = 0, clen = 0;
    EVP_EncryptUpdate(ctx, ciphertext.data(), &len,
        (const unsigned char*)plaintext.data(), plaintext.size());
    clen = len;
    EVP_EncryptFinal_ex(ctx, ciphertext.data() + clen, &len);
    clen += len;
    unsigned char tag[16];
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag);
    EVP_CIPHER_CTX_free(ctx);
    ciphertext.resize(clen);

    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new(keyHolder_.getPublicKey(), nullptr);
    EVP_PKEY_encrypt_init(pctx);
    EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_OAEP_PADDING);
    size_t encKeyLen = 0;
    EVP_PKEY_encrypt(pctx, nullptr, &encKeyLen, aesKey, 32);
    std::vector<unsigned char> encKey(encKeyLen);
    EVP_PKEY_encrypt(pctx, encKey.data(), &encKeyLen, aesKey, 32);
    EVP_PKEY_CTX_free(pctx);

    std::vector<unsigned char> blob;
    uint16_t ekl = (uint16_t)encKeyLen;
    blob.push_back(ekl >> 8); blob.push_back(ekl & 0xFF);
    blob.insert(blob.end(), encKey.begin(), encKey.end());
    blob.insert(blob.end(), iv, iv + 12);
    blob.insert(blob.end(), ciphertext.begin(), ciphertext.end());
    blob.insert(blob.end(), tag, tag + 16);

    return toBase64(blob);
}

std::string HybridCryptoService::decrypt(const std::string& ciphertextB64) {
    auto blob = fromBase64(ciphertextB64);
    if (blob.size() < 2) throw std::runtime_error("blob too short");

    size_t off = 0;
    uint16_t ekl = ((uint16_t)blob[0] << 8) | blob[1]; off += 2;
    std::vector<unsigned char> encKey(blob.begin()+off, blob.begin()+off+ekl); off += ekl;
    unsigned char iv[12];
    memcpy(iv, blob.data()+off, 12); off += 12;
    size_t ctLen = blob.size() - off - 16;
    std::vector<unsigned char> ct(blob.begin()+off, blob.begin()+off+ctLen); off += ctLen;
    unsigned char tag[16];
    memcpy(tag, blob.data()+off, 16);

    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new(keyHolder_.getPrivateKey(), nullptr);
    EVP_PKEY_decrypt_init(pctx);
    EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_OAEP_PADDING);
    size_t aesKeyLen = 256;
    unsigned char aesKey[256];
    if (EVP_PKEY_decrypt(pctx, aesKey, &aesKeyLen, encKey.data(), encKey.size()) <= 0)
        throw std::runtime_error("RSA decrypt failed");
    EVP_PKEY_CTX_free(pctx);

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr);
    EVP_DecryptInit_ex(ctx, nullptr, nullptr, aesKey, iv);
    std::vector<unsigned char> plain(ct.size());
    int len = 0, plen = 0;
    EVP_DecryptUpdate(ctx, plain.data(), &len, ct.data(), ct.size());
    plen = len;
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, tag);
    int ret = EVP_DecryptFinal_ex(ctx, plain.data()+plen, &len);
    EVP_CIPHER_CTX_free(ctx);
    if (ret <= 0) throw std::runtime_error("GCM tag verification failed - tampered packet");
    plen += len;
    plain.resize(plen);
    return std::string(plain.begin(), plain.end());
}

std::string HybridCryptoService::sha256hex(const std::string& data) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char*)data.data(), data.size(), hash);
    std::ostringstream oss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    return oss.str();
}

