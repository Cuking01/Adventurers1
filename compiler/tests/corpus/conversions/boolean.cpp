struct Switch {
    int state;
    explicit operator bool() const { return state > 1; }
    explicit operator int() const { return state; }
};
int main() {
    Switch a{3}, b{1};
    bool enabled(a);
    bool other{b};
    int n(a);
    if (a && !b && !other) n += static_cast<int>(b) + int(a);
    return enabled + n + (a ? 10 : 0) + static_cast<bool>(b) + a.operator int();
}
