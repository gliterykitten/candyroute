// SPDX-License-Identifier: GPL-3.0-or-later
// Signatures and tunnel keys, all through OpenSSL.
#pragma once
#include <string>

namespace cr {

/// Ed25519. `key` is the signer's public key in base64, `signature` the raw 64 bytes.
bool signedBy(const std::string& key, const std::string& message, const std::string& signature);

struct KeyPair { std::string secret, open; };   // WireGuard keys, base64
KeyPair newDeviceKey();                         // empty when there is no randomness to be had
std::string openKeyOf(const std::string& secret);

std::string fromBase64(const std::string& s);   // "" when it isn't
std::string toBase64(const std::string& s);

}  // namespace cr
