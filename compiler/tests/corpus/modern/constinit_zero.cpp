struct Table {
    int n;
    int cost = 5;
};
constinit int first;
constinit int values[3];
constinit Table state{};
int main() {
    static constinit Table team[2]{};
    return ++first + values[1] + state.n + state.cost + ++team[1].n + team[0].cost;
}
