#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace adventure {

// Little-endian limbs. Numeric seeds stay convenient for scripts, fixtures
// and simulation batches. Use generate() for a new unpredictable match.
struct Seed {
    std::array<std::uint64_t, 4> words{};
    constexpr Seed(std::uint64_t value = 0) : words{value} {}
    bool operator==(const Seed&) const = default;
    Seed& operator++();
    static Seed generate();
    static Seed parse(std::string_view text);
    std::string str() const;
};

// One stream per consumer. Never rewind a script's stream between decisions.
class RandomStream {
    using Block = std::array<std::uint32_t, 16>;
    Block input_, block_{};
    unsigned next_ = 16;
    bool exhausted_ = false;
    void refill();

public:
    explicit RandomStream(const Seed& seed, std::uint64_t nonce = 0, std::uint64_t counter = 0);
    std::uint64_t operator()();
};

} // namespace adventure
