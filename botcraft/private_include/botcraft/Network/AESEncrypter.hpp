#pragma once

#ifdef USE_ENCRYPTION

#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include <array>
#endif
#if PROTOCOL_VERSION > 758 /* > 1.18.2 */
#include <string>
#endif
#include <vector>

struct evp_cipher_ctx_st;
typedef struct evp_cipher_ctx_st EVP_CIPHER_CTX;
#if PROTOCOL_VERSION > 758 /* > 1.18.2 */ && PROTOCOL_VERSION < 761 /* < 1.19.3 */
struct rsa_st;
typedef struct rsa_st RSA;
#endif

namespace Botcraft
{
    class AESEncrypter
    {
    public:
        AESEncrypter();
        ~AESEncrypter();
#if PROTOCOL_VERSION < 759 /* < 1.19 */
        /// @brief Initialize the encryption context for this connection
        /// @param pub_key Server public key
        /// @param input_nonce Server input nonce
        /// @param raw_shared_secret Output shared secret
        /// @param encrypted_nonce Input nonce encrypted using server public key key
        /// @param encrypted_shared_secret Shared secret encrypted using server public key
        void Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_nonce,
            std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_nonce, std::vector<unsigned char>& encrypted_shared_secret);
#elif PROTOCOL_VERSION < 761 /* < 1.19.3 */
        /// @brief Initialize the encryption context for this connection
        /// @param pub_key Server public key
        /// @param input_nonce Server input nonce
        /// @param private_key Player private RSA certificate
        /// @param raw_shared_secret Output shared secret
        /// @param encrypted_shared_secret Shared secret encrypted using server public key
        /// @param salt Output random salt used to compute the signature
        /// @param salted_nonce_signature Output signature of the salted nonce
        void Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_nonce, RSA* private_key,
            std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_shared_secret,
            long long int& salt, std::vector<unsigned char>& salted_nonce_signature);
#elif PROTOCOL_VERSION < 778 /* < 26.4 */
        /// @brief Initialize the encryption context for this connection
        /// @param pub_key Server public key
        /// @param input_nonce Server input nonce
        /// @param raw_shared_secret Output shared secret
        /// @param encrypted_shared_secret Shared secret encrypted using server public key
        /// @param encrypted_challenge Output encrypted challenge
        void Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_nonce,
            std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_shared_secret,
            std::vector<unsigned char>& encrypted_challenge);
#else
        /// @brief Start the X25519 key stuff and initialize the encryption context for this connection
        /// @param server_key Server public key (X.509 encoded)
        /// @param server_id Server name
        /// @param client_name Player name
        /// @param salt
        /// @param should_authenticate
        /// @param client_key Output client public key (X.509 encoded)
        /// @param signature Output integrity digest
        /// @param server_hash Output hash to send to the session server when joining
        void Init(const std::vector<unsigned char>& server_key, const std::string& server_id, const std::string& client_name,
            const unsigned long long int salt, const bool should_authenticate,
            std::vector<unsigned char>&client_key, std::array<unsigned char, 32>& signature, std::string& server_hash);
#endif
        std::vector<unsigned char> Encrypt(const std::vector<unsigned char>& in);
        std::vector<unsigned char> Decrypt(const std::vector<unsigned char>& in);

    private:
        EVP_CIPHER_CTX* encryption_context;
        EVP_CIPHER_CTX* decryption_context;
        unsigned int blocksize;
    };
}
#endif // USE_ENCRYPTION
