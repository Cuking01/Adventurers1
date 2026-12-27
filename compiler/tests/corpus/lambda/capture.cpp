int main() {
    int rate = 2;
    int total = 1;
    auto add = [rate, &total](int amount) {
        total += rate * amount;
        return total;
    };
    rate = 5;
    int first = add(3);
    total -= 2;
    int second = add(2);
    return first * 100 + second * 10 + total;
}
