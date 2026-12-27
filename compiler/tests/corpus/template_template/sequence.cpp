template <class T, T... Values> struct Sequence {
    static constexpr int total = (0 + ... + Values);
};
template <template <class V, V...> class List> constexpr int score() {
    return List<int, 1, 4, 7>::total + List<int>::total;
}
static_assert(score<Sequence>() == 12);
int main() {
    return score<Sequence>();
}
