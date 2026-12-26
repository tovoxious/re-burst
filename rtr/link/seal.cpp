// SPDX-License-Identifier: GPL-3.0-or-later
// The link's keys, sealed packets and pasted lines (link.hpp), on Windows' own cryptography.
#include "link.hpp"

#include <bcrypt.h>

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace rtr_link {
namespace {

constexpr size_t number_bytes = 8;
constexpr size_t tag_bytes = 16;
constexpr char line_start[] = "rtr1";
constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

void need(NTSTATUS status, const char* what) {
    if (status < 0)
        throw std::runtime_error(std::string("Windows' cryptography failed: ") + what);
}

Key digest(const Key* key, const uint8_t* data, size_t size) {
    Key out;
    need(BCryptHash(key != nullptr ? BCRYPT_HMAC_SHA256_ALG_HANDLE : BCRYPT_SHA256_ALG_HANDLE,
                    key != nullptr ? const_cast<PUCHAR>(key->data()) : nullptr,
                    key != nullptr ? static_cast<ULONG>(key->size()) : 0, const_cast<PUCHAR>(data),
                    static_cast<ULONG>(size), out.data(), static_cast<ULONG>(out.size())),
         "hash");
    return out;
}

std::array<uint8_t, 12> packet_nonce(bool host, uint64_t number) {
    std::array<uint8_t, 12> nonce{};
    nonce[0] = host ? 1 : 2;
    std::memcpy(&nonce[4], &number, sizeof number);
    return nonce;
}

} // namespace

Nonce random_nonce() {
    Nonce out;
    need(BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG),
         "random numbers");
    return out;
}

Key hash(const uint8_t* data, size_t size) { return digest(nullptr, data, size); }
Key keyed_hash(const Key& key, const uint8_t* data, size_t size) { return digest(&key, data, size); }
Key text_key(const std::string& words) { return hash(reinterpret_cast<const uint8_t*>(words.data()), words.size()); }

Seal::Seal(const Key& key, bool host) : host_(host) {
    need(BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_AES_ALGORITHM, nullptr, 0), "AES");
    need(BCryptSetProperty(algorithm_, BCRYPT_CHAINING_MODE,
                           reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                           sizeof BCRYPT_CHAIN_MODE_GCM, 0),
         "GCM");
    need(BCryptGenerateSymmetricKey(algorithm_, &key_, nullptr, 0, const_cast<PUCHAR>(key.data()),
                                    static_cast<ULONG>(key.size()), 0),
         "key");
}

Seal::~Seal() {
    if (key_ != nullptr)
        BCryptDestroyKey(key_);
    if (algorithm_ != nullptr)
        BCryptCloseAlgorithmProvider(algorithm_, 0);
}

Bytes Seal::close(const Bytes& plain) {
    const uint64_t number = ++sent_;
    auto nonce = packet_nonce(host_, number);
    Bytes packet(1 + number_bytes + plain.size() + tag_bytes);
    packet[0] = 'D';
    std::memcpy(&packet[1], &number, number_bytes);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce.data();
    info.cbNonce = static_cast<ULONG>(nonce.size());
    info.pbTag = &packet[1 + number_bytes + plain.size()];
    info.cbTag = tag_bytes;
    ULONG written = 0;
    need(BCryptEncrypt(key_, const_cast<PUCHAR>(plain.data()), static_cast<ULONG>(plain.size()), &info, nullptr, 0,
                       &packet[1 + number_bytes], static_cast<ULONG>(plain.size()), &written, 0),
         "seal");
    return packet;
}

std::optional<Bytes> Seal::open(const uint8_t* packet, size_t size) {
    if (size <= 1 + number_bytes + tag_bytes || packet[0] != 'D')
        return std::nullopt;
    constexpr uint64_t remembered = 1024;
    uint64_t number;
    std::memcpy(&number, &packet[1], number_bytes);
    uint64_t& word = seen_[number % remembered / 64];
    const uint64_t bit = uint64_t{1} << (number % 64);
    if (number == 0 || number + remembered <= newest_ || (number <= newest_ && (word & bit) != 0))
        return std::nullopt;
    auto nonce = packet_nonce(!host_, number);
    Bytes plain(size - 1 - number_bytes - tag_bytes);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce.data();
    info.cbNonce = static_cast<ULONG>(nonce.size());
    info.pbTag = const_cast<PUCHAR>(&packet[size - tag_bytes]);
    info.cbTag = tag_bytes;
    ULONG written = 0;
    if (BCryptDecrypt(key_, const_cast<PUCHAR>(&packet[1 + number_bytes]), static_cast<ULONG>(plain.size()), &info,
                      nullptr, 0, plain.data(), static_cast<ULONG>(plain.size()), &written, 0) < 0)
        return std::nullopt;
    // Only a real packet moves the window: the numbers between the last newest and this one are not seen yet.
    if (number > newest_) {
        if (number - newest_ >= remembered)
            seen_.fill(0);
        else
            for (uint64_t skipped = newest_ + 1; skipped <= number; ++skipped)
                seen_[skipped % remembered / 64] &= ~(uint64_t{1} << (skipped % 64));
        newest_ = number;
    }
    word |= bit;
    return plain;
}

std::string write_line(const Line& line) {
    Bytes raw{static_cast<uint8_t>(line.host ? 1 : 2)};
    raw.insert(raw.end(), line.half.begin(), line.half.end());
    for (size_t i = 0; i < line.addresses.size() && i < most_addresses; ++i) {
        const Address& at = line.addresses[i];
        for (int shift = 24; shift >= 0; shift -= 8)
            raw.push_back(static_cast<uint8_t>(at.ip >> shift));
        raw.push_back(static_cast<uint8_t>(at.port >> 8));
        raw.push_back(static_cast<uint8_t>(at.port));
    }
    const Key check = hash(raw.data(), raw.size());
    raw.insert(raw.end(), check.begin(), check.begin() + 3);
    std::string out = line_start;
    uint32_t bits = 0;
    int held = 0;
    for (const uint8_t byte : raw) {
        bits = bits << 8 | byte;
        for (held += 8; held >= 6; held -= 6)
            out += digits[bits >> (held - 6) & 63];
    }
    if (held > 0)
        out += digits[bits << (6 - held) & 63];
    return out;
}

std::optional<Line> read_line(const std::string& text) {
    const size_t start = text.find_first_not_of(" \t\r\n");
    const size_t end = text.find_last_not_of(" \t\r\n");
    if (start == std::string::npos || text.compare(start, 4, line_start) != 0)
        return std::nullopt;
    Bytes raw;
    uint32_t bits = 0;
    int held = 0;
    for (size_t i = start + 4; i <= end; ++i) {
        const char* const digit = std::strchr(digits, text[i]);
        if (text[i] == 0 || digit == nullptr)
            return std::nullopt;
        bits = bits << 6 | static_cast<uint32_t>(digit - digits);
        if ((held += 6) >= 8)
            raw.push_back(static_cast<uint8_t>(bits >> (held -= 8)));
    }
    constexpr size_t fixed = 1 + sizeof(Nonce);
    if (raw.size() < fixed + 6 + 3 || (raw.size() - fixed - 3) % 6 != 0 || (raw[0] != 1 && raw[0] != 2))
        return std::nullopt;
    const Key check = hash(raw.data(), raw.size() - 3);
    if (std::memcmp(check.data(), &raw[raw.size() - 3], 3) != 0)
        return std::nullopt;
    Line line;
    line.host = raw[0] == 1;
    std::memcpy(line.half.data(), &raw[1], line.half.size());
    for (size_t at = fixed; at + 6 <= raw.size() - 3 && line.addresses.size() < most_addresses; at += 6)
        line.addresses.push_back({static_cast<uint32_t>(raw[at]) << 24 | static_cast<uint32_t>(raw[at + 1]) << 16 |
                                      static_cast<uint32_t>(raw[at + 2]) << 8 | raw[at + 3],
                                  static_cast<uint16_t>(raw[at + 4] << 8 | raw[at + 5])});
    return line;
}

} // namespace rtr_link
