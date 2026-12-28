template <class T> T& sample();
template <class T> struct Wrap {
    using Ref = decltype(*sample<T>());
    T value;
    constexpr Ref operator*() const { return *value; }
};
constexpr int run() {
    int item = 5;
    Wrap<int*> pointer{&item};
    Wrap<Wrap<int*>> nested{pointer};
    Wrap<Wrap<Wrap<int*>>> outer{nested};
    *outer += 4;
    return item + *nested;
}
static_assert(run() == 18);
int main() {
    return run();
}
