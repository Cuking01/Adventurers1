struct Score {
    int value;
    Score(int n) : value(n) {}
    Score(const Score& other) : value(other.value + 1) {}
    Score(Score&& other) : value(other.value + 2) {}
};

Score snapshot(const Score score) { return score; }

int main() {
    Score copy = snapshot(Score(7));
    return copy.value;
}
