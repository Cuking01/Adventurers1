struct Target {
    int cost = 4;
    virtual Target* self() = 0;
    virtual const Target& inspect() const = 0;
};
struct Pad {
    int marker = 17;
};
struct Selected : Pad, Target {
    int priority = 8;
    Selected* self() override { return this; }
    const Selected& inspect() const override { return *this; }
};
struct Chosen final : Selected {
    int id = 5;
    Chosen* self() override { return this; }
    const Chosen& inspect() const override { return *this; }
};
int main() {
    Chosen object;
    Target* t = &object;
    Selected* s = &object;
    if (t->self() != t || s->self() != s || &t->inspect() != t || &s->inspect() != s) return -1;
    s->self()->priority += t->inspect().cost;
    return 100 * s->inspect().priority + t->self()->cost + object.self()->id;
}
