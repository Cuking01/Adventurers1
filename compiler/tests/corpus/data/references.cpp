int& pick(int& a, int& b, bool first) { return first ? a : b; }

void adjust(int& value, const int& bonus) {
    value += bonus;
    value += bonus * 2;
}

int main() {
    int a = 7;
    int b = 9;
    adjust(pick(a, b, true), b);
    adjust(pick(a, b, false), b);
    return a * 100 + b;
}
