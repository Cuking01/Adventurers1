struct Cost {
    int value;
    Cost(int n) : value(n) {}
    Cost(const Cost&) = delete;
    Cost(Cost&&) = delete;
};

Cost price(int level) { return Cost(level * 3); }

struct Skill {
    Cost cost;
    Skill(int level) : cost(price(level)) {}
};

int main() {
    Skill skill(4);
    return skill.cost.value;
}
