template <class... V> auto factory(V... start) {
    return [... values(start)](auto n) mutable {
        ((values += n), ...);
        return (0 + ... + values);
    };
}
int main() {
    auto f = factory(1, 2, 3);
    auto a = f(1);
    auto g = f;
    auto b = f(3);
    return a * 100 + b * 10 + g(2) + factory()(4);
}
