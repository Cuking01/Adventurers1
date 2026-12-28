template <class T> struct Team {
    template <class> struct Slot;
};
template <class V> template <class W> struct Team<V>::Slot {
    W amount;
    constexpr explicit Slot(W n) : amount(n) {}
};
Team<int>::Slot base{7};
int main() {
    constexpr Team<bool>::Slot bonus(3);
    static_assert(bonus.amount == 3);
    return base.amount + bonus.amount;
}
