// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/cxx0x-initializer-stdinitializerlist.cpp,
// PR12119 and Decay.
#include <initializer_list>

template<class T>
int sum(std::initializer_list<std::initializer_list<T>> rows) {
    int total = 0;
    for (auto row : rows)
        for (auto value : row)
            total += value;
    return total;
}
int main() {
    std::initializer_list<int> first{2, 3};
    auto strings = {"X", "YZ", "BCD"};
    int count = 0;
    for (auto text : strings)
        while (*text++) ++count;
    return sum({{1, 2}, {4, 5}}) + sum({first, {7, 12}}) + count;
}
