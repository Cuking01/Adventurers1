struct Token {
    int value;
    constexpr auto ref() -> auto& { return value; }
    constexpr auto pointer() -> const auto* { return &value; }
};
constexpr int run() {
    Token t{3};
    auto cell = [](Token& a) -> auto&& { return a.value; };
    auto ptr = [](Token& a) -> auto* { return &a.value; };
    t.ref() += 4;
    *ptr(t) += 2;
    cell(t) += 1;
    return *t.pointer();
}
static_assert(run() == 10);
int main() {
    return run();
}
