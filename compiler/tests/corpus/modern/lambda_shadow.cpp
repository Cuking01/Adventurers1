struct Tracer {
    int* count;
    Tracer(int* c) : count(c) {}
    Tracer(const Tracer& t) : count(t.count) { ++*count; }
};
int main() {
    int count = 0;
    Tracer a(&count);
    int b = 7;
    auto f = [=]<class T>(T x) {
        int a = x + 1;
        return a + b;
    };
    return count * 100 + f(2);
}
