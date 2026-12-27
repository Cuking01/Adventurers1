constexpr int pick(double) { return 2; }
constexpr int pick(int) { return 3; }
template<class T> constexpr int exact(T value) { return value + 10; }
constexpr int exact(int value) { return value + 20; }

static_assert(pick('x') == 3);
static_assert(pick(true) == 3);
static_assert(exact(2) == 22);
static_assert(exact('a') == 107);
int main() {
    return 1000 * pick(true) + 100 * pick(3.5) + exact(5) + exact<int>(7);
}
