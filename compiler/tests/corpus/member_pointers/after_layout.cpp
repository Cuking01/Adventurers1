struct Values {
    int a, b;
    static constexpr auto key = &Values::b;
    static constexpr int Values::*first = &Values::a;
    virtual int total() const { return this->*key + this->*first; }
};
struct Derived : Values {};
struct Leaf : Derived {};
int level(int Leaf::*) {
    return 2;
}
int level(int Derived::*) {
    return 1;
}
int main() {
    Values value;
    value.a = 90;
    value.b = 7;
    return value.*Values::key + value.total() + level(Values::first);
}
