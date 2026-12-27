struct Points {
    int value;
    Points& operator=(int& n) {
        value = ++n;
        return *this;
    }
    Points& operator=(int&& n) {
        value = 2 * n;
        return *this;
    }
    template <class T> Points& operator-=(T& x) {
        value -= int(x);
        ++x;
        return *this;
    }
};
int main() {
    Points p{};
    int a = 2;
    p = a;
    auto before = p.value;
    p = 12;
    double x = 4;
    p -= x;
    return before * 1000 + p.value * 10 + int(x) + a;
}
