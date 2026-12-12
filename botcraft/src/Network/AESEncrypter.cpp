#ifdef USE_ENCRYPTION

#include "botcraft/Network/AESEncrypter.hpp"
#include "botcraft/Utilities/Logger.hpp"
#include <openssl/aes.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include <chrono>
#include <random>

#if PROTOCOL_VERSION > 758 /* > 1.18.2 */
#include <openssl/pem.h>

#include <array>
#endif

#if PROTOCOL_VERSION > 777 /* > 26.3 */
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>

#include <stdexcept>
#include <string_view>
#endif

namespace Botcraft
{
    AESEncrypter::AESEncrypter()
    {
        blocksize = 0;
        encryption_context = nullptr;
        decryption_context = nullptr;
    }

    AESEncrypter::~AESEncrypter()
    {
        if (encryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(encryption_context);
            encryption_context = nullptr;
        }

        if (decryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(decryption_context);
            decryption_context = nullptr;
        }
    }


#if PROTOCOL_VERSION < 778 /* < 26.4 */
#if PROTOCOL_VERSION < 759 /* < 1.19 */
    void AESEncrypter::Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_nonce,
        std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_nonce, std::vector<unsigned char>& encrypted_shared_secret)
#elif PROTOCOL_VERSION < 761 /* < 1.19.3 */
    void AESEncrypter::Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_nonce, RSA* private_key,
        std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_shared_secret,
        long long int& salt, std::vector<unsigned char>& salted_nonce_signature)
#else
    void AESEncrypter::Init(const std::vector<unsigned char>& pub_key, const std::vector<unsigned char>& input_challenge,
        std::vector<unsigned char>& raw_shared_secret, std::vector<unsigned char>& encrypted_shared_secret,
        std::vector<unsigned char>& encrypted_challenge)
#endif
    {
        const unsigned char* pub_key_ptr = pub_key.data();

        RSA* rsa = d2i_RSA_PUBKEY(nullptr, &pub_key_ptr, static_cast<long>(pub_key.size()));

        std::mt19937 random_gen(static_cast<unsigned int>(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::uniform_int_distribution<unsigned int> random_dist(0, 255);

        raw_shared_secret = std::vector<unsigned char>(AES_BLOCK_SIZE);

        for (int i = 0; i < AES_BLOCK_SIZE; ++i)
        {
            raw_shared_secret[i] = random_dist(random_gen);
        }

        int rsa_size = RSA_size(rsa);

        encrypted_shared_secret = std::vector<unsigned char>(rsa_size);
        RSA_public_encrypt(AES_BLOCK_SIZE, raw_shared_secret.data(), encrypted_shared_secret.data(), rsa, RSA_PKCS1_PADDING);
#if PROTOCOL_VERSION < 759 /* < 1.19 */
        // Pre-1.19 behaviour, compute encrypted nonce
        encrypted_nonce = std::vector<unsigned char>(rsa_size);
        RSA_public_encrypt(static_cast<int>(input_nonce.size()), input_nonce.data(), encrypted_nonce.data(), rsa, RSA_PKCS1_PADDING);
#elif PROTOCOL_VERSION < 761 /* < 1.19.3 */
        // 1.19, 1.19.1 and 1.19.2 behaviour, signature of salted nonce
        // Generate random salt
        salt = std::uniform_int_distribution<long long int>(std::numeric_limits<long long int>::min(), std::numeric_limits<long long int>::max())(random_gen);
        std::array<unsigned char, 8> salt_bytes;
        for (int i = 0; i < 8; ++i)
        {
            salt_bytes[i] = static_cast<unsigned char>((salt >> (8 * (7 - i))) & 0xFF);
        }
        // Compute salted nonce hash
        std::array<unsigned char, SHA256_DIGEST_LENGTH> salted_hash;
        SHA256_CTX sha256;
        SHA256_Init(&sha256);
        SHA256_Update(&sha256, input_nonce.data(), input_nonce.size());
        SHA256_Update(&sha256, salt_bytes.data(), salt_bytes.size());
        SHA256_Final(salted_hash.data(), &sha256);

        // Compute signature
        const int private_key_size = RSA_size(private_key);
        salted_nonce_signature = std::vector<unsigned char>(private_key_size);
        unsigned int salted_nonce_signature_size;
        RSA_sign(NID_sha256, salted_hash.data(), static_cast<unsigned int>(salted_hash.size()), salted_nonce_signature.data(), &salted_nonce_signature_size, private_key);
        salted_nonce_signature.resize(salted_nonce_signature_size);
#else
        // 1.19.3 behaviour, back to compute encrypted challenge
        encrypted_challenge = std::vector<unsigned char>(rsa_size);
        RSA_public_encrypt(static_cast<int>(input_challenge.size()), input_challenge.data(), encrypted_challenge.data(), rsa, RSA_PKCS1_PADDING);
#endif
        RSA_free(rsa);

        if (encryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(encryption_context);
            encryption_context = nullptr;
        }

        encryption_context = EVP_CIPHER_CTX_new();
        EVP_EncryptInit_ex(encryption_context, EVP_aes_128_cfb8(), nullptr, raw_shared_secret.data(), raw_shared_secret.data());

        if (decryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(decryption_context);
            decryption_context = nullptr;
        }

        decryption_context = EVP_CIPHER_CTX_new();
        EVP_DecryptInit_ex(decryption_context, EVP_aes_128_cfb8(), nullptr, raw_shared_secret.data(), raw_shared_secret.data());

        blocksize = EVP_CIPHER_block_size(EVP_aes_128_cfb8());
    }
#else
    void AESEncrypter::Init(
        const std::vector<unsigned char>& server_key, const std::string& server_id, const std::string& client_name,
        const unsigned long long int salt, const bool should_authenticate,
        std::vector<unsigned char>& client_key, std::array<unsigned char, 32>& signature, std::string& server_hash
    )
    {
        // From SessionKeyExchange with side A: server, side B: client
        const unsigned char* server_key_ptr = server_key.data();
        EVP_PKEY* server_pkey = d2i_PUBKEY(nullptr, &server_key_ptr, static_cast<long>(server_key.size()));
        if (server_pkey == nullptr || EVP_PKEY_id(server_pkey) != EVP_PKEY_X25519)
        {
            EVP_PKEY_free(server_pkey);
            throw std::runtime_error("Server key is not a valid X25519 key");
        }

        // Generate the client key pair
        EVP_PKEY* client_pkey = nullptr;
        EVP_PKEY_CTX* keygen_context = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
        EVP_PKEY_keygen_init(keygen_context);
        EVP_PKEY_keygen(keygen_context, &client_pkey);
        EVP_PKEY_CTX_free(keygen_context);

        client_key = std::vector<unsigned char>(i2d_PUBKEY(client_pkey, nullptr));
        unsigned char* client_key_ptr = client_key.data();
        i2d_PUBKEY(client_pkey, &client_key_ptr);

        std::array<unsigned char, 32> shared_secret;
        size_t shared_secret_size = shared_secret.size();
        EVP_PKEY_CTX* derive_context = EVP_PKEY_CTX_new(client_pkey, nullptr);
        EVP_PKEY_derive_init(derive_context);
        EVP_PKEY_derive_set_peer(derive_context, server_pkey);
        EVP_PKEY_derive(derive_context, shared_secret.data(), &shared_secret_size);
        EVP_PKEY_CTX_free(derive_context);
        EVP_PKEY_free(client_pkey);
        EVP_PKEY_free(server_pkey);

        // Big endian salt bytes
        std::array<unsigned char, 8> salt_bytes;
        for (int i = 0; i < 8; ++i)
        {
            salt_bytes[i] = static_cast<unsigned char>((salt >> (8 * (7 - i))) & 0xFF);
        }
        std::vector<unsigned char> hkdf_salt(salt_bytes.begin(), salt_bytes.end());
        hkdf_salt.insert(hkdf_salt.end(), {
            0x2C, 0x57, 0xD3, 0x11, 0xD9, 0xDA, 0xF2, 0x87, // 3195254534265565831L
            0x73, 0x38, 0x2F, 0x89, 0x2C, 0x0A, 0x48, 0xFC, // 8302438179253405948L
            0x5E, 0x4A, 0xC3, 0x55, 0x53, 0x3C, 0x9A, 0x90  // 6794457759077931664L
        });

        auto hkdf = [&](const std::string& info, const size_t size) {
            std::vector<unsigned char> output(size);
            size_t output_size = output.size();
            EVP_PKEY_CTX* hkdf_context = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr);
            EVP_PKEY_derive_init(hkdf_context);
            EVP_PKEY_CTX_set_hkdf_md(hkdf_context, EVP_sha256());
            EVP_PKEY_CTX_set1_hkdf_salt(hkdf_context, hkdf_salt.data(), static_cast<int>(hkdf_salt.size()));
            EVP_PKEY_CTX_set1_hkdf_key(hkdf_context, shared_secret.data(), static_cast<int>(shared_secret.size()));
            EVP_PKEY_CTX_add1_hkdf_info(hkdf_context, reinterpret_cast<const unsigned char*>(info.data()), static_cast<int>(info.size()));
            EVP_PKEY_derive(hkdf_context, output.data(), &output_size);
            EVP_PKEY_CTX_free(hkdf_context);
            return output;
        };

        const std::string auth_params = "a=" + server_id + ";b=" + client_name;
        const std::string connection_params = auth_params + ";protocol=" + std::to_string(PROTOCOL_VERSION);

        const std::vector<unsigned char> server_to_client_key = hkdf("a_to_b;" + connection_params, 16);
        const std::vector<unsigned char> client_to_server_key = hkdf("b_to_a;" + connection_params, 16);
        const std::vector<unsigned char> authenticate_key     = hkdf("authenticate;" + auth_params, 32);
        const std::vector<unsigned char> verify_key           = hkdf("verify;" + auth_params, 32);

        // From SessionKeys.computeIntegrityDigest
        std::vector<unsigned char> verify_data;
        for (int i = 0; i < 4; ++i)
        {
            verify_data.push_back(static_cast<unsigned char>((PROTOCOL_VERSION >> (8 * (3 - i))) & 0xFF));
        }
        verify_data.push_back(43);
        verify_data.insert(verify_data.end(), salt_bytes.begin(), salt_bytes.end());
        verify_data.push_back(43);
        verify_data.push_back(should_authenticate ? 1 : 2);
        verify_data.push_back(43);
        verify_data.insert(verify_data.end(), server_id.begin(), server_id.end());
        verify_data.push_back(43);
        verify_data.insert(verify_data.end(), server_key.begin(), server_key.end());
        verify_data.push_back(43);
        verify_data.insert(verify_data.end(), client_name.begin(), client_name.end());
        verify_data.push_back(43);
        verify_data.insert(verify_data.end(), client_key.begin(), client_key.end());
        unsigned int digest_size = 0;
        HMAC(EVP_sha256(), verify_key.data(), static_cast<int>(verify_key.size()),
            verify_data.data(), verify_data.size(), signature.data(), &digest_size);

        // From SessionKeys.computeKeysAuthenticationDigest
        std::vector<unsigned char> authenticate_data(server_key.begin(), server_key.end());
        authenticate_data.push_back(43);
        authenticate_data.insert(authenticate_data.end(), client_key.begin(), client_key.end());
        std::array<unsigned char, 32> authenticate_digest;
        HMAC(EVP_sha256(), authenticate_key.data(), static_cast<int>(authenticate_key.size()),
            authenticate_data.data(), authenticate_data.size(), authenticate_digest.data(), &digest_size);

        constexpr std::string_view base32hex_alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUV";
        server_hash.clear();
        for (int i = 0; i < 25; i += 5)
        {
            unsigned long long int group = 0;
            for (int j = 0; j < 5; ++j)
            {
                group = (group << 8) | authenticate_digest[i + j];
            }
            for (int j = 7; j >= 0; --j)
            {
                server_hash.push_back(base32hex_alphabet[(group >> (5 * j)) & 0x1F]);
            }
        }

        // From StreamCryptoUtils.IVGenerator, we need to emulate java random with the signature seed
        unsigned int signature_hash = 1;
        for (const unsigned char c : signature)
        {
            signature_hash = 31 * signature_hash + static_cast<unsigned int>(static_cast<signed char>(c));
        }
        unsigned long long int seed = (static_cast<unsigned long long int>(static_cast<int>(signature_hash)) ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1);
        std::array<unsigned char, 32> ivs;
        for (int i = 0; i < 32; i += 4)
        {
            seed = (seed * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1);
            const unsigned int random_int = static_cast<unsigned int>(seed >> 16);
            for (int j = 0; j < 4; ++j)
            {
                ivs[i + j] = static_cast<unsigned char>((random_int >> (8 * j)) & 0xFF);
            }
        }

        if (encryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(encryption_context);
            encryption_context = nullptr;
        }

        encryption_context = EVP_CIPHER_CTX_new();
        EVP_EncryptInit_ex(encryption_context, EVP_aes_128_cfb8(), nullptr, client_to_server_key.data(), ivs.data() + 16);

        if (decryption_context != nullptr)
        {
            EVP_CIPHER_CTX_free(decryption_context);
            decryption_context = nullptr;
        }

        decryption_context = EVP_CIPHER_CTX_new();
        EVP_DecryptInit_ex(decryption_context, EVP_aes_128_cfb8(), nullptr, server_to_client_key.data(), ivs.data());

        blocksize = EVP_CIPHER_block_size(EVP_aes_128_cfb8());
    }
#endif

    std::vector<unsigned char> AESEncrypter::Encrypt(const std::vector<unsigned char>& in)
    {
        if (encryption_context == nullptr)
        {
            LOG_WARNING("Warning, trying to encrypt packet while encryption is not initialized yet");
            return in;
        }

        std::vector<unsigned char> output;
        int size = 0;

        output.resize(in.size() + blocksize);
        EVP_EncryptUpdate(encryption_context, output.data(), &size, in.data(), static_cast<int>(in.size()));
        output.resize(size);

        return output;
    }

    std::vector<unsigned char> AESEncrypter::Decrypt(const std::vector<unsigned char>& in)
    {
        if (decryption_context == nullptr)
        {
            LOG_WARNING("Warning, trying to decrypt packet while decryption is not initialized yet");
            return in;
        }

        std::vector<unsigned char> output;
        int size = 0;

        output.resize(in.size() + blocksize);
        EVP_DecryptUpdate(decryption_context, output.data(), &size, in.data(), static_cast<int>(in.size()));
        output.resize(size);

        return output;
    }
}
#endif // USE_ENCRYPTION
