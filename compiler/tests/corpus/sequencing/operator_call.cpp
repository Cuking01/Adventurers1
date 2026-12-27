int order = 0;

struct Balance {
    int value = 0;
    Balance& operator+=(int amount) {
        value += amount;
        return *this;
    }
};

Balance balance;

Balance& account() {
    order = order * 10 + 1;
    return balance;
}

int amount() {
    order = order * 10 + 2;
    return 5;
}

int main() {
    account() += amount();
    int assignment = order;
    order = 0;
    account().operator+=(amount());
    if (balance.value != 10) return -1;
    return assignment * 100 + order;
}
