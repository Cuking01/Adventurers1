constexpr int value = 13;
constexpr auto p = &value;
constexpr auto* q = p;
static_assert(*p == 13 && *q == 13);
int main() {
    return *p + *q;
}
