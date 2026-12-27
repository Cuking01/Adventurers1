template<class X>
struct Box {
    struct Inner { X x; };
    using value_type = X;
    using nested_type = Inner;
};
template<class T> using Nested = typename Box<T>::nested_type;
template<class Outer> typename Outer::value_type get(const Outer& obj) {
    return obj.x;
}
struct Item {
    using value_type = int;
    int x;
};
int main() {
    Nested<int> a{7};
    Box<double>::Inner b{3.5};
    Box<int>::value_type n = 1;
    Item c{9};
    return 100 * a.x + int(b.x * 10) + n + get(c);
}
