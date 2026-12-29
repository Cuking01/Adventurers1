namespace policy {
template <class T> constexpr int points(T) {
    return 10;
}
} // namespace policy

template <class T> constexpr int imported(T n) {
    using policy::points;
    return points(n);
}

template <class T> struct Rule {
    constexpr int score(T n) const { return policy::points(n); }
};

auto score = [](auto n) {
    using namespace policy;
    return points(n);
};

namespace policy {
constexpr int points(int) {
    return 2;
}
} // namespace policy
static_assert(imported(1) == 10);
static_assert(Rule<int>{}.score(1) == 10);

int main() {
    return imported(1) + Rule<int>{}.score(1) + score(1) + score(1.0) + policy::points(1);
}
