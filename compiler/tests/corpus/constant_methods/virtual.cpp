struct Base {
    virtual int read(int n) const = 0;
};
struct Sub : Base {
    int n = 5;
    int read(int amount) const override { return amount + n; }
};
constexpr auto get = &Base::read;
int main() {
    Sub impl;
    return (impl.*get)(9);
}
