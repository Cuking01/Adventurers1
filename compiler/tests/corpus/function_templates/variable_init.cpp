template<int N> int counter(N);
template<class T> int spare;
template<class T> T slots{3};
template<auto N> auto add([](auto x) { return x + N; });
template<class T> int query(T) { return 11; }

int main() {
    ++counter<6>;
    ++spare<int>;
    ++slots<unsigned>;
    return add<7>(counter<6>) + add<1>(slots<int>) + spare<int> + spare<bool> + slots<unsigned> + query(0);
}
