// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/cxx0x-initializer-aggregates.cpp, aggregate::bracing.
struct Pair { int first, second; };
struct Wrapper { int value; };
struct Row { int data[2]; };
struct Record {
    int head[2];
    Pair pair;
    Wrapper tags[2];
    Row row;
};
constexpr int checksum(const Record& r) {
    return r.head[0] + r.head[1] * 2 + r.pair.first * 3 + r.pair.second * 4
         + r.tags[0].value * 5 + r.tags[1].value * 6 + r.row.data[0] * 7 + r.row.data[1] * 8;
}
constexpr Record flat{2, 4, 5, 7, 9, 11, 13, 17};
constexpr Record partial{2, 4, 5, 7, 9, 11};
static_assert(checksum(flat) == 391);
static_assert(checksum(partial) == 164);
int main() {
    Record nested{{2, 4}, {5, 7}, {{9}, {11}}, {{13, 17}}};
    Record mixed{{2, 4}, {5, 7}, {9, 11}, {13, 17}};
    return checksum(nested) + checksum(mixed) - checksum(flat);
}
