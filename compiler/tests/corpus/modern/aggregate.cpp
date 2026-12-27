struct Action {
    int target = -1;
    int priority = 4;
    bool operator==(const Action&) const = default;
};

consteval int scale(int n) { return n * 3; }
constinit int bias = scale(5);

int main() {
    Action a{.target = 2};
    Action b{.target = 2, .priority = 4};
    return a == b ? bias * a.priority + b.target : -1;
}
