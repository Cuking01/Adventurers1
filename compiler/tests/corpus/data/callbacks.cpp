using Score = int (*)(int);
int low(int hp) { return -hp; }
int high(int hp) { return hp; }

Score scores[] = {&low, high};

int rank(bool prefer_low, int hp) {
    Score score = scores[prefer_low ? 0 : 1];
    if (score == nullptr) return 0;
    return score(hp);
}

int main() { return rank(true, 99) * 100 + rank(false, 75); }
