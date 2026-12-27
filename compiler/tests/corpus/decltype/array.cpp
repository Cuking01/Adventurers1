int main() {
    int scores[] = {7, 2, 9};
    decltype(scores) bonus = {1, 4, 2};
    decltype((scores)) row = scores;
    row[1] += bonus[1];
    bonus[2] = row[0];
    return scores[1] * 100 + scores[2] * 10 + bonus[2];
}
