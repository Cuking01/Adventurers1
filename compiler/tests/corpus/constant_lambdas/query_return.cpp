constexpr auto evaluate = [](auto first, auto second) -> decltype(first + second) { return first + second; };
static_assert(evaluate(2, 3) == 5);
static_assert(evaluate(1.25, 2) == 3.25);
int main() {
    return int(evaluate(1.25, 2) * 4);
}
