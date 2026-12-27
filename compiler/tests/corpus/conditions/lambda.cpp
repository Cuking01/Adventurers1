int main() {
    int offset = 2;
    auto score = [=](int n) {
        int total = 0;
        while (int value = n--) {
            if (int distance = value - offset; int weight = distance * distance) total += weight;
        }
        return total;
    };
    return score(5);
}
