class Score {
    int value;
public:
    explicit Score(int n) : value(n) {}
    Score operator+(const Score& x) const { return Score(value + x.value); }
    int get() const { return value; }
};

int evaluate(int value) { return value - 1; }
int evaluate(const Score& score, int scale = 4) { return score.get() * scale; }

int main() {
    Score low(8);
    Score high(9);
    return evaluate(low + high) * 100 + evaluate(high, 2) + evaluate(12);
}
