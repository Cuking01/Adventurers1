union Mark {
    int slot;
    double chance;
};
struct Region {
    int count;
    Mark marks[2];
};
union Target {
    Mark single;
    Region area;
    int range[6];
};
constexpr Target table[]{
    {.single = {.chance = 0.25}}, {.area = {2, {{3}, {.chance = 0.75}}}}, {.range = {10, 20, 30}}};
constexpr int pick() {
    auto t = table[1];
    t.area.marks[0].chance = 0.5;
    int sum = int((t.area.marks[0].chance + t.area.marks[1].chance) * 100);
    t = table[0];
    sum += int(t.single.chance * 100);
    t.single.slot = 7;
    t = table[2];
    return sum + t.range[1];
}
static_assert(pick() == 170);
static_assert(table[1].area.marks[0].slot == 3);
int main() {
    return pick() + table[2].range[2];
}
