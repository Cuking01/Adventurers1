template <class> struct Price;
template <class Value> struct Price {
    Value amount;
    constexpr explicit Price(Value n) : amount(n) {}
};

template <class T, int N, int Max = N + 1> struct Samples;
template <class U, int I, int Count> struct Samples {
    static constexpr int capacity = Count;
};

int main() {
    Price cost(5);
    return cost.amount * Samples<int, 3>::capacity;
}
