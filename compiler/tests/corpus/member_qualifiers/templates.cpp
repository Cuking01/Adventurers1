struct Mixer {
    template <class T> constexpr int mix(T n) & { return n + 2; }
    template <class T> constexpr int mix(T n) && { return n + 4; }
    template <class T> constexpr int mix(T n) const& { return n + 6; }
    template <class T> constexpr int operator()(T n) & { return mix(n); }
    template <class T> constexpr int operator()(T n) && { return static_cast<Mixer&&>(*this).mix(n); }
};

template <> constexpr int Mixer::mix<int>(int n) && {
    return n + 8;
}

constexpr int value() {
    Mixer m{};
    const Mixer c{};
    return m(1) + Mixer{}(2) + Mixer{}.mix('A') + c.mix(3) + Mixer{}.mix<int>(4);
}

static_assert(value() == 103);
int main() {
    return value();
}
