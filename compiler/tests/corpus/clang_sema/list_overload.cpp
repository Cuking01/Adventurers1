// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/cxx0x-initializer-stdinitializerlist.cpp,
// overloaded_call and RefVersusInitList.
#include <initializer_list>

struct Pair { int key, value; };
struct Number {
    int value;
    Number(int n) : value(n) {}
};
int shape(std::initializer_list<int> data) { return data.size(); }
int shape(std::initializer_list<Pair> data) { return 10 * data.size(); }
int rank(std::initializer_list<int>) { return 1; }
int rank(std::initializer_list<Number>) { return -1; }
int select(const Number&) = delete;
int select(std::initializer_list<Number> data) { return data.begin()->value; }

int main() {
    auto flat = shape({7, 8, 9});
    auto nested = shape({{1, 2}, {3, 4}, {}});
    return flat + nested + rank({4, 2, 1}) + select({Number{8}});
}
