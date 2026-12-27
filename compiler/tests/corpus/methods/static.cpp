struct Health {
    int current;
    int capacity;
    static int limit(int x, int cap) { return x < cap ? x : cap; }

    void heal(int amount) { current = limit(current + amount, capacity); }
    void heal() { heal(5); }
};

int main() {
    Health hp{19, 30};
    hp.heal();
    int mid = hp.current;
    hp.heal(12);
    return mid * 100 + Health::limit(hp.current, 28);
}
