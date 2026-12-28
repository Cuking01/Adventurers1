namespace policy {
struct Base {
    int bonus;
};
} // namespace policy
template <int N> struct Plan {
    template <int K> struct Step;
};
template <int Size> template <int Current> struct Plan<Size>::Step : policy::Base {
    typename Plan<Size>::template Step<Current + 1>* next;
    int points() const { return Size + Current + bonus; }
};
int main() {
    Plan<6>::Step<3> late{{7}, nullptr};
    Plan<6>::Step<2> first{{5}, &late};
    return first.points() + first.next->points();
}
