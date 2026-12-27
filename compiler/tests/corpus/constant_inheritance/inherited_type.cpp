struct State {
    using Count = int;
    Count n;
};
template <class Base> struct Policy : Base {
    using typename Base::Count;
    constexpr Count value(Count x) const { return this->n + x; }
};
constexpr int run() {
    Policy<State> p{{4}};
    return p.value(7);
}

static_assert(run() == 11);
int main() {
    return run();
}
