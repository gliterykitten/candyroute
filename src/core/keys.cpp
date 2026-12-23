// SPDX-License-Identifier: GPL-3.0-or-later
#include "keys.h"

#include <openssl/evp.h>

#include <memory>
#include <vector>

namespace cr {

using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
static const unsigned char* bytes(const std::string& s) { return reinterpret_cast<const unsigned char*>(s.data()); }

std::string fromBase64(const std::string& s) {
  if (s.empty() || s.size() % 4 || s.size() > (1 << 24)) return {};
  std::string out(s.size() / 4 * 3, '\0');
  const int n = EVP_DecodeBlock(reinterpret_cast<unsigned char*>(out.data()), bytes(s), int(s.size()));
  if (n < 0) return {};
  out.resize(size_t(n) - (s.back() == '=') - (s[s.size() - 2] == '='));
  return out;
}

std::string toBase64(const std::string& s) {
  std::string out((s.size() + 2) / 3 * 4 + 1, '\0');
  out.resize(size_t(EVP_EncodeBlock(reinterpret_cast<unsigned char*>(out.data()), bytes(s), int(s.size()))));
  return out;
}

bool signedBy(const std::string& key, const std::string& message, const std::string& signature) {
  const std::string raw = fromBase64(key);
  if (raw.size() != 32 || signature.size() != 64) return false;
  const Key k(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, bytes(raw), raw.size()), EVP_PKEY_free);
  const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> c(EVP_MD_CTX_new(), EVP_MD_CTX_free);
  return k && c && EVP_DigestVerifyInit(c.get(), nullptr, nullptr, nullptr, k.get()) == 1 &&
         EVP_DigestVerify(c.get(), bytes(signature), signature.size(), bytes(message), message.size()) == 1;
}

static std::string half(EVP_PKEY* k, bool secret) {
  unsigned char b[32];
  size_t n = sizeof b;
  if (!k || (secret ? EVP_PKEY_get_raw_private_key(k, b, &n) : EVP_PKEY_get_raw_public_key(k, b, &n)) != 1 || n != 32) return {};
  return toBase64({reinterpret_cast<char*>(b), n});
}

KeyPair newDeviceKey() {
  EVP_PKEY* k = nullptr;
  const std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> c(EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr), EVP_PKEY_CTX_free);
  if (!c || EVP_PKEY_keygen_init(c.get()) != 1 || EVP_PKEY_keygen(c.get(), &k) != 1) return {};
  const Key own(k, EVP_PKEY_free);
  return {half(k, true), half(k, false)};
}

std::string openKeyOf(const std::string& secret) {
  const std::string raw = fromBase64(secret);
  if (raw.size() != 32) return {};
  const Key k(EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, bytes(raw), raw.size()), EVP_PKEY_free);
  return half(k.get(), false);
}

}  // namespace cr
