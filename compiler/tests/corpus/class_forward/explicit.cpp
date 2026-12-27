template <class T> struct Reward {
    T value;
    int apply() const { return value; }
};
using Special = Reward<int>;
Special* current;

template <> struct Reward<int>;
template <> struct Reward<int>;
template <> struct Reward<int> {
    int value, extra;
    int apply() const { return value + extra; }
};

int main() {
    Special boosted{12, 9};
    current = &boosted;
    Reward<char> normal{'A'};
    return current->apply() + normal.apply();
}
