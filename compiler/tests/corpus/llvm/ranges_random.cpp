// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for advcc from llvmorg-18.1.8 libcxx/test/std/algorithms/
// alg.modifying.operations/{alg.random.sample/ranges_sample,alg.random.shuffle/ranges_shuffle}.pass.cpp.
// See README.md for changes and LICENSE.TXT for the license and notices.
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <random>
#include <vector>

struct Generator {
    static constexpr std::size_t min() { return 0; }
    static constexpr std::size_t max() { return 255; }
    std::size_t operator()() { flip = !flip; return flip; }
    bool flip = false;
};
struct Bad {
    static constexpr std::size_t min() { return 255; }
    static constexpr std::size_t max() { return 0; }
    std::size_t operator()() const;
};
template<class I, class O, class G>
concept CanSample = requires(I first, O out, G g) {
    std::ranges::sample(first, first, out, 2, g);
};
template<class I, class G>
concept CanShuffle = requires(I first, G g) { std::ranges::shuffle(first, first, g); };

static_assert(std::uniform_random_bit_generator<Generator>);
static_assert(!std::uniform_random_bit_generator<Bad>);
static_assert(CanSample<int*, int*, Generator>);
static_assert(CanSample<int*, std::back_insert_iterator<std::vector<int>>, Generator>);
static_assert(!CanSample<int*, const int*, Generator>);
static_assert(!CanSample<int*, int*, Bad>);
static_assert(CanShuffle<int*, Generator>);
static_assert(!CanShuffle<const int*, Generator>);
static_assert(!CanShuffle<int*, Bad>);

// libstdc++ 13 calls the ordinary algorithms, which also expect result_type.
struct LegacyGenerator : Generator { using result_type = std::size_t; };
int main() {
    int data[] = {1, 2, 3, 4, 5, 6};
    int out[2]{};
#ifdef __ADV_SAMPLE_ALGORITHMS
    Generator g;
#else
    LegacyGenerator g;
#endif
    if (std::ranges::sample(data, out, 2, g) != out + 2) return __LINE__;
    if (out[0] >= out[1] || out[0] < 1 || out[1] > 6) return __LINE__;
    if (std::ranges::shuffle(data, g) != data + 6) return __LINE__;
    std::sort(data, data + 6);
    for (int i = 0; i < 6; ++i) if (data[i] != i + 1) return __LINE__;
    return 0;
}
