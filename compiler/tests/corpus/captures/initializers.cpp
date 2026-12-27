int main() {
    int score = 3;
    auto apply = [score = score + 1, original(score), doubled{score * 2}, &target = score](int extra) {
        target += extra;
        return score * 100 + original * 10 + doubled;
    };
    score = 1;
    int result = apply(8);
    return result * 10 + score;
}
