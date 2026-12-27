int main() {
    int scores[] = {2, 6, 8};
    auto apply = [scores, &target = scores[1], original = scores]() mutable {
        scores[0] += 1;
        target = original[0] + scores[0];
        return target + scores[1];
    };
    scores[0] = 3;
    int n = apply();
    return 100 * n + 10 * scores[0] + scores[1];
}
