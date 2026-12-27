int count = 3;
struct Score {
    int n;
    Score(int& v) : n(++v) {}
};
Score& edit(Score& s) {
    count *= 2;
    return s;
}
int main() {
    Score s(count);
    edit(s) = count;
    return s.n * 100 + count;
}
