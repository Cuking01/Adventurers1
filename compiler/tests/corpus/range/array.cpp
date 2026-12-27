int main() {
    int values[] = {1, 2, 3, 4, 5};
    for (int& value : values) {
        if (value == 2) continue;
        value *= 2;
    }
    int total = 0;
    for (int value : values) {
        if (value == 8) break;
        total += value;
    }
    return total * 100 + values[4];
}
