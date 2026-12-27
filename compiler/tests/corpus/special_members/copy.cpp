struct Charge {
    int amount;
    Charge(int value) : amount(value) {}
    Charge(const Charge& other) : amount(other.amount + 1) {}
};

struct Skill {
    Charge cost{4};
};

struct Order {
    Skill skill;
    int target = 3;
};

int price(Order order) { return order.skill.cost.amount; }

int main() {
    Order original;
    Order copy = original;
    int quoted = price(copy);
    return original.skill.cost.amount * 1000 + copy.skill.cost.amount * 100
         + quoted * 10 + copy.target;
}
