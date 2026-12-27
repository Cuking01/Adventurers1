#include <new>

int created = 0;
int destroyed = 0;
struct Counter {
    int id;
    Counter() : id(++created) {}
    ~Counter() { destroyed = destroyed * 10 + id; }
};

int consume(int n) {
    Counter* p = new Counter[n];
    int total = 0;
    for (int i = 0; i < n; ++i)
        total += p[i].id;
    delete[] p;
    return total;
}

int main() {
    int sum = consume(3);
    sum += consume(0);
    return sum * 1000 + destroyed;
}
