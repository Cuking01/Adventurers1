struct Score {
    int old = 0;
    Score& operator+=(int& value) {
        old = ++value;
        return *this;
    }
};
struct Extra : Score {
    using Score::operator+=;
    Extra& operator+=(double value) {
        old += int(value);
        return *this;
    }
};
int v = 2;
Extra& get(Extra& x) {
    v *= 3;
    return x;
}
int main() {
    Extra x;
    get(x) += v;
    x += 2.0;
    return v * 10 + x.old;
}
