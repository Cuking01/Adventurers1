struct Pad {
    int marker = 5;
};
struct Result {
    int id = 19;
};
struct Detailed : Pad, Result {
    int cost = 3;
};

struct Provider {
    virtual const Result* current(bool ok) = 0;
    virtual Result& next() = 0;
};
struct Plan : Pad, Provider {
    Detailed value;
    int seen = 0;
    Detailed* current(bool ok) override {
        ++seen;
        return ok ? &value : nullptr;
    }
    Detailed& next() override {
        ++value.id;
        return value;
    }
};

int score(Provider* p) {
    if (p->current(false)) return -1;
    const Result* first = p->current(true);
    Result& second = p->next();
    if (first != &second) return -2;
    return second.id;
}

int main() {
    Plan plan;
    int result = score(&plan);
    Detailed* d = plan.current(true);
    return 100 * result + d->cost + 10 * plan.seen;
}
