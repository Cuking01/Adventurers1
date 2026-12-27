template <class... T> struct Pack {
    template <class U> Pack(U) {}
    static constexpr int count = sizeof...(T);
};
template <class A, class B> struct P {
    A x;
    B y;
};
template <class... T> Pack(T...) -> Pack<T...>;
template <class A, class B> Pack(P<A, B>) -> Pack<A, B>;
int main() {
    P<int, int> p{1, 2};
    Pack x(p);
    return decltype(x)::count;
}
