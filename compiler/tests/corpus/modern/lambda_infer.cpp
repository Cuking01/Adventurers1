template <class T> struct Weight {
    using Type = T;
    T value;
};
int main() {
    int x = 8;
    auto measure = [=]<class U>(U a, auto adjustment) {
        using T = typename U::Type;
        T score = a.value * 2 + x;
        return score + adjustment;
    };
    x = 2;
    return int(measure(Weight<double>{3.5}, 2)) + measure(Weight<int>{4}, 1);
}
