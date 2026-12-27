constexpr int length(const char* text) {
    auto p = text;
    while (*p)
        ++p;
    return p - text;
}
constexpr char hero[] = "mage";
static_assert(length(hero) == 4);
static_assert(length("warrior") == 7);
static_assert(length(hero + 2) == 2);
int main() {
    return length("archer") + length(hero);
}
