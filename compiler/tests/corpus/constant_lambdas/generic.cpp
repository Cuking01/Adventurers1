constexpr auto scale = [](auto factor, auto value) { return factor * value; };
static_assert(scale(3, 5) == 15);
static_assert(scale(2.5, 4) == 10);
constexpr auto boost = []<class T>(T value) { return value + 3; };
constexpr int amount = boost.operator()<int>(scale(3, 4));
int main() {
    return int(scale(0.5, 10)) + boost(amount);
}
