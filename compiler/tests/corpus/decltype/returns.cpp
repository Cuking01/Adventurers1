struct Charge {
    int value;
};

decltype(auto) read(Charge& c) { return c.value; }
decltype(auto) edit(Charge& c) { return (c.value); }
auto snapshot(Charge& c) { return (c.value); }

int main() {
    Charge charge{7};
    decltype(auto) before = read(charge);
    decltype(auto) current = edit(charge);
    decltype(auto) copy = snapshot(charge);
    current += 2;
    edit(charge) -= 4;
    return before * 1000 + copy * 100 + current * 10 + charge.value;
}
