template <class Kind, class T> struct Slot {
    T value;
};
struct Skill {};
struct Item {};
struct Plan : Slot<Skill, double>, Slot<Item, int> {};

template <class T> int skill(const Slot<Skill, T>& slot) {
    return int(10 * slot.value);
}
template <class Kind, class T> int item(const Slot<Kind, T>& slot) {
    return slot.value;
}
template <class T> int priority(const Slot<Skill, T>&) {
    return 1;
}
template <class T> int priority(const T&) {
    return 2;
}
template <class T> struct Weight {
    static constexpr int value = 3;
};
template <class T> struct Weight<Slot<Skill, T>> {
    static constexpr int value = 4;
};
static_assert(Weight<Plan>::value == 3);

int main() {
    Plan p{{3.5}, {8}};
    // The explicit and fixed kinds each discard a different base.
    // priority prefers its exact match over a derived-to-base conversion.
    return skill(p) * 100 + item<Item>(p) * 10 + priority(p);
}
