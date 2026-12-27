int trace;
struct Attempt {
    int number;
    explicit Attempt(int value) : number(value) { trace = trace * 10 + number; }
    ~Attempt() { trace = trace * 10 + number + 4; }
};
int main() {
    int n = 0;
    {
    retry:
        Attempt current(++n);
        if (current.number < 3) goto retry;
    }
    return trace;
}
