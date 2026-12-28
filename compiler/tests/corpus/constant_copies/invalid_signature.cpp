struct Count {
    int value;
    constexpr explicit Count(int n) : value(n) {}
    template <class T> constexpr Count(T) : value(99) {}
};

constexpr int run() {
    Count one{12};
    Count two(one);
    return two.value;
}

static_assert(run() == 12);
int main() {
    return run();
}
