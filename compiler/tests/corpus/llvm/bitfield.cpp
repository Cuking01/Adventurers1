// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from clang/test/SemaCXX/bitfield.cpp (llvmorg-18.1.8, see README.md).
#include <type_traits>

struct Fields { unsigned n : 2; };
Fields t;
static_assert(std::is_same_v<decltype(t.n), unsigned>);
static_assert(std::is_same_v<decltype(+t.n), int>);
static_assert(std::is_same_v<decltype(t.n + 0), int>);
static_assert(std::is_same_v<decltype(t.n = 0), unsigned&>);
static_assert(std::is_same_v<decltype(t.n += 0), unsigned&>);
static_assert(std::is_same_v<decltype(t.n *= 0), unsigned&>);
static_assert(std::is_same_v<decltype(+(t.n = 0)), int>);
static_assert(std::is_same_v<decltype(+(t.n += 0)), int>);
static_assert(std::is_same_v<decltype(+(t.n *= 0)), int>);
static_assert(std::is_same_v<decltype(++t.n), unsigned&>);
static_assert(std::is_same_v<decltype(--t.n), unsigned&>);
static_assert(std::is_same_v<decltype(+(++t.n)), int>);
static_assert(std::is_same_v<decltype(+(--t.n)), int>);
static_assert(std::is_same_v<decltype(t.n++), unsigned>);
static_assert(std::is_same_v<decltype(t.n--), unsigned>);
// GCC 13 retains the narrow integral promotion here. Keep the original
// Clang expectations for advcc, and test the actual result types above on all hosts.
#if defined(__GNUC__) && !defined(__clang__) && !defined(__ADVCC__)
using Promoted = decltype(+(t.n++));
static_assert(std::is_same_v<Promoted, int> || std::is_same_v<Promoted, unsigned>);
static_assert(std::is_same_v<decltype(+(t.n--)), Promoted>);
#else
static_assert(std::is_same_v<decltype(+(t.n++)), unsigned>);
static_assert(std::is_same_v<decltype(+(t.n--)), unsigned>);
#endif
int main() {
    t.n = 3;
    if (++t.n != 0) return __LINE__;
    if (t.n-- != 0) return __LINE__;
    if (t.n != 3) return __LINE__;
    return 0;
}
