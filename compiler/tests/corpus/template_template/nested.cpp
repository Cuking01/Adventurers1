template <class T> struct Box {
    T n;
};
template <template <class> class C> struct Wrapper {
    C<int> item;
};
template <template <template <class> class> class Layer> struct Stack {
    Layer<Box> bottom;
};

template <template <class> class C> constexpr int read(const Wrapper<C>& w) {
    return w.item.n;
}
constexpr Stack<Wrapper> data{{{7}}};
static_assert(read(data.bottom) == 7);
int main() {
    return read(data.bottom);
}
