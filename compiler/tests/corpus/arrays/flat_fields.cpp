struct Board {
    int steps[2][2];
    int budget;
};
struct Team {
    char names[2][5];
    int id;
};

constexpr Board preset{1, 2, 3, 4, 5};
constexpr Team side{"bob", "ice", 7};
constexpr char text[] = {"red"};
constexpr char names[][2][4] = {"a", "bb", "c"};
static_assert(preset.steps[1][0] == 3 && preset.budget == 5);
static_assert(side.names[1][1] == 'c' && side.names[0][4] == 0);
static_assert(sizeof(text) / sizeof(char) == 4 && names[1][0][0] == 'c' && names[1][1][0] == 0);
int main() {
    Board current{2, 4, {3}, 9};
    char roster[][2][4] = {"x", "yy", {{"z"}}};
    return current.steps[1][0] * 10 + current.steps[1][1] + current.budget + roster[1][0][0] - 'x' + side.id;
}
