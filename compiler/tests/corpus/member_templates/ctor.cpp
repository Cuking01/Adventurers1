template<class T>
struct Bucket {
    T value;
    template<class U>
    explicit Bucket(U x) : value{static_cast<T>(x)} {}
    template<class U> U as() const { return static_cast<U>(value); }
    template<class U> void combine(const Bucket<U>& b) { value += b.template as<T>(); }
    template<class U> static U blend(T a, U b) { return static_cast<U>(a) * b; }
};
int main() {
    Bucket<int> a(4.7);
    Bucket<double> b{5};
    a.combine(b);
    return a.as<int>() * 10 + int(Bucket<int>::blend<double>(3, 2.0));
}
