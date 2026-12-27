constexpr int amount(const int (&values)[4]) {
    return 4;
}
constexpr int amount(const int (&values)[2]) {
    return 2;
}
static_assert(amount({3, 5}) == 2);
static_assert(amount({3, 5, 7}) == 4);
int main() {
    return amount({2}) * 10 + amount({1, 2, 3});
}
