/*
 * ISC License
 *
 * Copyright (c) 2013-2024
 * Frank Denis <j at pureftpd dot org>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
// ChaCha20 block function adapted from D. J. Bernstein's public-domain
// chacha-merged.c (20080118) via libsodium 1.0.20-RELEASE, ISC notice above.
// https://github.com/jedisct1/libsodium/blob/1.0.20-RELEASE/src/libsodium/crypto_stream/chacha20/ref/chacha20_ref.c
// Original 64-bit nonce and 64-bit block counter. Generate words directly.
#include "random.hpp"
#include <bit>
#include <charconv>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <cerrno>
#include <sys/random.h>
#endif

namespace adventure {

Seed Seed::generate() {
    Seed seed;
    auto* dest = reinterpret_cast<unsigned char*>(seed.words.data());
    constexpr unsigned bytes = 32;
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, dest, bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("BCryptGenRandom failed");
#else
    unsigned done = 0;
    while (done < bytes) {
        auto n = getrandom(dest + done, bytes - done, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error("getrandom failed");
        done += static_cast<unsigned>(n);
    }
#endif
    return seed;
}

Seed& Seed::operator++() {
    for (auto& word : words)
        if (++word != 0) break;
    return *this;
}

Seed Seed::parse(std::string_view text) {
    Seed seed;
    auto parseWord = [](std::string_view s, std::uint64_t& word, int base) {
        const auto end = s.data() + s.size();
        auto result = std::from_chars(s.data(), end, word, base);
        if (result.ec != std::errc{} || result.ptr != end)
            throw std::invalid_argument("invalid seed");
    };
    if (text.starts_with("0x") || text.starts_with("0X")) {
        text.remove_prefix(2);
        if (text.empty() || text.size() > 64) throw std::invalid_argument("invalid seed width");
        for (auto& word : seed.words) {
            const auto start = text.size() > 16 ? text.size() - 16 : 0;
            parseWord(text.substr(start), word, 16);
            if (!start) break;
            text.remove_suffix(16);
        }
    } else {
        if (text.empty()) throw std::invalid_argument("empty seed");
        parseWord(text, seed.words.front(), 10);
    }
    return seed;
}

std::string Seed::str() const {
    if (!(words[1] | words[2] | words[3])) return std::to_string(words[0]);
    std::string out = "0x";
    for (auto i = words.rbegin(); i != words.rend(); ++i)
        for (int shift = 60; shift >= 0; shift -= 4)
            out.push_back("0123456789abcdef"[(*i >> shift) & 15]);
    return out;
}

RandomStream::RandomStream(const Seed& seed, std::uint64_t nonce, std::uint64_t counter)
    : input_{0x61707865, 0x3320646e, 0x79622d32, 0x6b206574} {
    auto put = [&](unsigned i, std::uint64_t value) {
        input_[i] = static_cast<std::uint32_t>(value);
        input_[i + 1] = static_cast<std::uint32_t>(value >> 32);
    };
    for (unsigned i = 0; i < seed.words.size(); ++i) put(4 + 2 * i, seed.words[i]);
    put(12, counter);
    put(14, nonce);
}

static void quarter(std::uint32_t& a, std::uint32_t& b, std::uint32_t& c, std::uint32_t& d) {
    a += b;
    d = std::rotl(d ^ a, 16);
    c += d;
    b = std::rotl(b ^ c, 12);
    a += b;
    d = std::rotl(d ^ a, 8);
    c += d;
    b = std::rotl(b ^ c, 7);
}

void RandomStream::refill() {
    if (exhausted_) throw std::overflow_error("ChaCha20 stream exhausted");
    auto x = input_;
    for (unsigned i = 0; i < 10; ++i) {
        quarter(x[0], x[4], x[8], x[12]);
        quarter(x[1], x[5], x[9], x[13]);
        quarter(x[2], x[6], x[10], x[14]);
        quarter(x[3], x[7], x[11], x[15]);
        quarter(x[0], x[5], x[10], x[15]);
        quarter(x[1], x[6], x[11], x[12]);
        quarter(x[2], x[7], x[8], x[13]);
        quarter(x[3], x[4], x[9], x[14]);
    }
    for (unsigned i = 0; i < x.size(); ++i) block_[i] = x[i] + input_[i];
    next_ = 0;
    if (++input_[12] == 0 && ++input_[13] == 0) exhausted_ = true;
}

std::uint64_t RandomStream::operator()() {
    if (next_ == block_.size()) refill();
    const unsigned i = next_;
    next_ += 2;
    return block_[i] | (std::uint64_t(block_[i + 1]) << 32);
}

} // namespace adventure
