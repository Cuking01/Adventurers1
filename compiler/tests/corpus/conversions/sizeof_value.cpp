using Number = int;
struct Score {
    int n;
    explicit Score(int x) : n(x) {}
};
int main() {
    int x = 5;
    int* p = &x;
    bool ok = sizeof(Number(++x)) == sizeof(Number) && sizeof(int(*p)) == sizeof(int) &&
              sizeof(Score(x)) == sizeof(Score) && sizeof(Score{3}) == sizeof(Score);
    int(*rows)[4] = (int(*)[4]) nullptr;
    int (*fn)(int) = (int (*)(int)) nullptr;
    return ok && !rows && !fn && x == 5;
}
