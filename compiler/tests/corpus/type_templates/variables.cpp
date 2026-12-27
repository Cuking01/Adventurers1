namespace rule {
template<int N> inline int count = N;
template<class T> inline constexpr int cap = T::capacity;
struct Actor { static constexpr int capacity = 11; };
template<int N> int next() { return ++count<N>; }
}
static_assert(rule::cap<rule::Actor> == 11);
int main() {
    int a = rule::next<3>();
    int b = rule::next<3>();
    int c = rule::next<1>();
    return a * 100 + b * 10 + c + rule::cap<rule::Actor>;
}
