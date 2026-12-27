constexpr auto title = "strength";
constexpr auto second = title + 2;
constexpr auto end = title + 8;
static_assert(second[1] == 'e' && end - title == 8);
int main() {
    return int(end - second) + *second;
}
