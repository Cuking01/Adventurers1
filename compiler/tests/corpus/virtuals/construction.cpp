int phases = 0;

struct Base {
    virtual int id() const { return 1; }
    void record() const { phases = phases * 10 + id(); }
    Base() { record(); }
    virtual ~Base() { record(); }
};

struct Leaf : Base {
    int id() const override { return 2; }
    Leaf() { record(); }
    ~Leaf() override { record(); }
};

int main() {
    {
        Leaf leaf;
        Base& base = leaf;
        base.record();
    }
    return phases;
}
