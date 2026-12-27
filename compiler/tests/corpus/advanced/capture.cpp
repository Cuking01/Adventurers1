template <class Fn>
int best(const int* p, int size, Fn score) {
    int winner = 0;
    for (int i = 1; i < size; ++i) {
        if (score(p[i]) > score(p[winner])) winner = i;
    }
    return winner;
}

int main() {
    int hp[] = {80, 90, 125, 25};
    int sign = -1;
    auto value = [sign](int x) { return sign * x; };
    auto reference = [&sign](int x) { return sign * x; };
    sign = 1;
    return 100 * best(hp, 4, value) + best(hp, 4, reference);
}
