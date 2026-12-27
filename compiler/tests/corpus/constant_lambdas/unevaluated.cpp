constexpr auto extent(const int (&values)[4]) {
    return [] { return sizeof(values) / sizeof(values[0]); };
}
constexpr int values[4] = {3, 4, 5, 6};
constexpr auto width = extent(values);
static_assert(width() == 4);
int main() {
    return width();
}
