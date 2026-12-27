int live;
struct Cost {
    int amount;
    Cost(int value, int factor = 2) : amount(value * factor) { ++live; }
    Cost(const Cost&) = delete;
    ~Cost() { --live; }
};
int score(Cost c) { return c.amount * 10 + live; }
int read(const Cost& c) { return c.amount * 10 + live; }
Cost get(int n) { return n; }
int main() {
    int first = score(3);
    int second = read(4);
    if (live) return -1;
    const Cost& c = 5;
    Cost d = get(6);
    return first + second + c.amount + d.amount + live;
}
