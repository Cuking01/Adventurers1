int trace;
struct Actor {
    virtual int cost() const;
    int score() const;
    virtual ~Actor();
};
struct Mage : Actor {
    int cost() const override;
    ~Mage() override;
};
int Actor::cost() const { return 2; }
int Actor::score() const { return cost() * 10 + Actor::cost(); }
Actor::~Actor() { trace = trace * 10 + 3; }
int Mage::cost() const { return 8; }
Mage::~Mage() { trace = trace * 10 + 7; }
int main() {
    int value;
    {
        Mage mage;
        Actor& actor = mage;
        value = actor.score();
    }
    return trace * 100 + value;
}
