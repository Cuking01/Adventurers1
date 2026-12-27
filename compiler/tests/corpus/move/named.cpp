int use(int& amount) {
    amount += 1;
    return 1;
}

int use(int&& amount) {
    amount += 3;
    return 2;
}

int main() {
    int stock = 4;
    int&& slot = static_cast<int&&>(stock);
    int first = use(slot);
    int second = use(static_cast<int&&>(slot));
    return first * 100 + second * 10 + stock;
}
