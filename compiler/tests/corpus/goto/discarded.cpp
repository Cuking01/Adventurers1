int main() {
    int score = 4;
    if constexpr (false) {
        goto finish;
    }
    ++score;
finish:
    return score;
}
