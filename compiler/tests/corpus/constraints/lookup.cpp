namespace handlers {
struct Target {
    int score;
};
int attack(const Target&);
} // namespace handlers
struct Disabled {
    int read() = delete;
};
class Hidden {
    int read();
};
struct Visible {
    int read() const;
};
template <class T> constexpr bool detected = requires(T& o) { attack(o); };
template <class T> constexpr int select(const T& o) {
    if constexpr (requires { o.score; })
        return o.score;
    else if constexpr (requires(T t) { t.read(); })
        return 2;
    else
        return 3;
}
static_assert(detected<handlers::Target> && !detected<Visible>);
static_assert(select(handlers::Target{7}) == 7);
static_assert(select(Disabled{}) == 3 && select(Hidden{}) == 3);
static_assert(select(Visible{}) == 2 && select(4) == 3);

int main() {
    int calls = 0;
    bool ok = requires { ++calls; };
    return int(ok) + 10 * calls + select(Visible{});
}
