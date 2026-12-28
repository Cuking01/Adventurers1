template <class T> struct Entry {
    T hp;
    auto score() const {
        typename T::Weight weight{3};
        return hp.value * weight;
    }
};
struct Stat {
    using Weight = int;
    int value;
};
int main() {
    Entry<int> plain{5};
    Entry<Stat> rated{Stat{4}};
    return plain.hp + rated.score();
}
