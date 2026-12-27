struct View {
    int* data;
    unsigned length;
    template<unsigned N> View(int (&input)[N]) : data(input), length(N) {}
    template<class F> int sum(F f) const {
        int value = 0;
        for (unsigned i = 0; i < length; ++i) value += f(data[i]);
        return value;
    }
};
int main() {
    int hp[] = {50, 60, 80};
    View view(hp);
    return view.sum([](int x) { return x / 2; });
}
