template <class T> constexpr int score(T weight) {
    auto combine = [weight](auto n) { return int(weight * n); };
    return combine(3) + combine(4.0);
}
constexpr int total = score(3) + score(2.5);
static_assert(total == 38);
int main() {
    return total + score(1);
}
