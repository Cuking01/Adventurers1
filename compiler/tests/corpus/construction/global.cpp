int serial = 0;

struct Counter {
    int id;
    int value = 2;
    Counter() : id(++serial) {}
    explicit Counter(int x) : id(++serial), value(x) {}
};

Counter a;
Counter b(a.value + 4);

int main() {
    Counter c;
    return a.id * 10000 + b.id * 1000 + b.value * 100 + c.id * 10 + c.value;
}
