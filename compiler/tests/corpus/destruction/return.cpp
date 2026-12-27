int available = 20;

struct Reserve {
    int cost;
    Reserve(int n) : cost(n) { available -= n; }
    ~Reserve() { available += cost; }
};

int spend(int x) {
    Reserve first(5);
    if (x > 0) {
        Reserve second(x);
        return available;
    }
    return available;
}

int main() {
    int during = spend(3);
    int after = available;
    int second = spend(0);
    return during * 10000 + after * 100 + second;
}
