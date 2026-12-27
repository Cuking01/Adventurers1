template <class T> int run(T value) {
    int step = 2;
    auto make = [=]<class V>(V seed) {
        return [=, total = seed]<class U>(U delta) mutable {
            total += delta * step;
            return total + value;
        };
    };
    auto update = make(3);
    int a = update(5);
    return a * 100 + update(2);
}
int main() {
    return run(1);
}
