// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-init-statement-template.cpp.
template<unsigned N> struct Queue { int count; };
struct Sample { int code; };
int probes;

template<unsigned N> Sample read(Queue<N> q) {
    ++probes;
    return {int(N) - q.count};
}
template<unsigned N> int reserve(Queue<N> q) {
    int score = 0;
    if (Sample current = read(q); current.code > 0)
        score += current.code;
    switch (Sample current = read(q); current.code) {
    case 2: return score * 5;
    default: return score;
    }
}

int main() {
    auto score = reserve(Queue<9>{7}) + reserve(Queue<32>{4});
    return score + probes;
}
