// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-constexpr-lambdas.cpp, test_capture_array.
struct Bounds { int sample, largest; };
constexpr auto scores(int v) {
    int values[] = {v, v * 2, v * 3};
    auto at = [&](auto i) { return values[i]; };
    int largest = at(2);
    return [=](auto i) { return Bounds{values[i], largest}; };
}
constexpr auto read = scores(4);
static_assert(read(0).sample == 4 && read(1).sample == 8 && read(0).largest == 12);
int main() {
    auto a = scores(6);
    return read(1).largest + a(1).sample + a(2).largest;
}
