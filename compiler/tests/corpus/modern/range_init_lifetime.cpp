int live = 0, drops = 0;

struct Bag {
    int values[3] = {1, 2, 3};
    Bag() { ++live; }
    ~Bag() {
        --live;
        ++drops;
    }
};

int main() {
    int sum = 0;
    for (Bag bag; int& value : bag.values) {
        if (live != 1) return -1;
        if (value == 2) break;
        sum += value;
    }
    if (live != 0) return -2;
    for (Bag bag; int value : bag.values) sum += value * live;
    return sum * 100 + drops * 10 + live;
}
