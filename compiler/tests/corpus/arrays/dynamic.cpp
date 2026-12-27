int count = 9;
int next() { return count++; }
int values[32] = {next(), next(), next()};
int score() {
    static int local[32] = {next(), next()};
    return ++local[0] + local[1] + local[31];
}
int main() {
    int total = score();
    total += score();
    return values[0] * 10000 + values[1] * 100 + values[2] + values[30] + total + count;
}
