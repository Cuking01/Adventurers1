struct Prices {
    static constexpr int table[] = {2, 3, 7};
    static constexpr const int* selected = table + 1;
};
Prices shared;
constexpr auto first = &Prices{}.table[0];
constexpr auto current = shared.selected;
constexpr auto last = Prices{}.table + 3;
static_assert(current == first + 1 && current[1] == 7 && last[-1] == 7);
static_assert(first == Prices::table && current == &Prices::table[1]);
int main() {
    const Prices* view = &shared;
    return *view->selected * 10 + int(last - first);
}
