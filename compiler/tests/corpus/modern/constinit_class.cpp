struct Rule {
    static constinit int budget;
    inline static constinit int costs[2] = {2, 3};
    inline static constinit auto calls = 1;
    static int pay() { return budget -= costs[calls++ % 2]; }
};
constinit int Rule::budget = 20;
int main() {
    int a = Rule::pay();
    int b = Rule::pay();
    return a * 100 + b;
}
