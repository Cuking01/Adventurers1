using Score = int (*)(int);
int score(int n) { return n + 3; }
int score(double d) { return int(d) + 20; }
int apply(Score f, int value) { return f(value); }
Score choose() { return score; }
Score table[] = {score, &score};

int main() {
    Score p = nullptr;
    p = &score;
    auto q = static_cast<int (*)(double)>(score);
    return apply(score, 2) * 100 + table[0](3) + table[1](4) + p(5) + choose()(6) + q(7.0);
}
