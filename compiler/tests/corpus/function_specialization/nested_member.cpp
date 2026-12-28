template <class Team> class Policy {
    int bonus = 3;

  public:
    template <class T> constexpr int score(T x) const { return int(x) + 1; }
};
template <> template <> constexpr int Policy<int>::score<double>(double x) const {
    return int(x) + bonus;
}
constexpr Policy<int> policy{};
static_assert(policy.score(3.0) == 6);
int main() {
    return policy.score(4.0) + policy.score(2) + Policy<char>{}.score(1.0);
}
