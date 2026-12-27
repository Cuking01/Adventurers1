int destroyed = 0;

struct Target {
    int id;
    const Target* address;
    Target(int v) : id(v), address(this) {}
    ~Target() { ++destroyed; }
};
Target makeTarget(int x) { return Target(x + 2); }

const int& fixed = 9;
const Target& active = makeTarget(5);
const int& id = Target(6).id;

int get(int i) {
    static const Target& cached = makeTarget(i);
    if (&cached != cached.address) return -1;
    return cached.id;
}

int main() {
    int a = get(2);
    int b = get(3);
    if (active.address != &active || destroyed != 0) return -1;
    return a * 10000 + b * 1000 + fixed * 100 + active.id * 10 + id;
}
