struct Cost {
    int value;
    constexpr operator int() & { return value; }
    constexpr operator int() const& { return value + 10; }
    constexpr explicit operator int() && { return value + 20; }
};

constexpr int fetch(int value) {
    return value;
}
constexpr int read() {
    Cost c{3};
    const Cost fixed{4};
    int implicit = Cost{5};
    return fetch(c) + fetch(fixed) + implicit + static_cast<int>(Cost{6});
}

static_assert(read() == 58);
int main() {
    return read();
}
