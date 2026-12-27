int main() {
    int data[] = {2, 4, 6};
    auto [a, b, c] = data;
    auto& [first, middle, last] = data;
    first += b;
    middle += 1;
    last -= a;
    c -= 3;
    return a * 1000 + c * 100 + data[0] * 10 + data[1] + data[2];
}
