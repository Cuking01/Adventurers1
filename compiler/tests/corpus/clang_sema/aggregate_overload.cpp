// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/cxx0x-initializer-aggregates.cpp, aggregate::overloaded_call.
struct Label {
    char symbol;
    constexpr Label(const char* text) : symbol(text[0]) {}
};
struct Numbers { int key, value; };
struct Named { int key; Label value; };
constexpr int get(Numbers v) { return v.key + v.value; }
constexpr int get(Named v) { return v.key + v.value.symbol; }
static_assert(get({3, 7}) == 10);
static_assert(get({2, "@"}) == 66);
static_assert(get({9}) == 9);
int main() {
    return get({9}) + get({3, 7}) + get({2, "@"});
}
