template <class T> struct Scoring {
    static auto score(T x) {
        return [x](T weight) { return weight * x; };
    }
};
auto make = &Scoring<int>::score;
int main() {
    auto f = make(7);
    return f(3);
}
