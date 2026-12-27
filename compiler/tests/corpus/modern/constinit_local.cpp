int total;
struct Move {
    int delta;
    int* score;
    constexpr Move(int points, int* target) : delta(points), score(target) {}
};
int apply() {
    constexpr int scale = 3;
    static constinit auto first = Move{scale + 2, &total};
    static constinit int& score = total;
    static constinit int weights[] = {2, 3, 4};
    *first.score += first.delta * weights[0]++;
    ++first.delta;
    return score;
}
int main() {
    int previous = apply();
    return previous * 100 + apply();
}
