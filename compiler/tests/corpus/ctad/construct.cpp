template <class T> class Box {
    T value;

  public:
    constexpr explicit Box(T x) : value(x) {}
    constexpr T get() const { return value; }
};
constexpr Box starting{4};
static_assert(starting.get() == 4);
int calls = 0;
double next() {
    return (++calls) * 0.5;
}
Box score(next());
int main() {
    Box local{next()};
    Box copy = local;
    auto temp = Box{next()};
    const Box other(8);
    int result = int((copy.get() + score.get() + temp.get()) * 10);
    return result + calls * 100 + other.get();
}
