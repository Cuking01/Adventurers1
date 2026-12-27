int counter;
int next() { return ++counter; }
struct Score {
    static int first;
    static int last;
    static int read();
};
int Score::first = next();
int between = next();
int Score::last = next();
int Score::read() { return first * 100 + between * 10 + last; }
int main() {
    Score a;
    int (*fn)() = Score::read;
    return fn() + a.first;
}
