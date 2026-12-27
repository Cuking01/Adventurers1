struct Base {
    int value = 8;
    virtual int score() const { return value; }
};

struct Twice final : Base {
    int score() const override { return Base::score() * 2; }
};

int evaluate(const Base* object) { return object->score(); }

int main() {
    Base a;
    Twice b;
    Base* p = &b;
    p->value = 9;
    Base sliced = b;
    return evaluate(&a) + 100 * evaluate(p) + 10000 * evaluate(&sliced);
}
