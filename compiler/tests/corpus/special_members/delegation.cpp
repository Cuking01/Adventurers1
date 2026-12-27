int trace = 0;

struct Timer {
    int ticks;
    Timer() : Timer{2} { trace = trace * 10 + 1; }
    Timer(int seconds) : Timer(seconds, 40) { trace = trace * 10 + 2; }
    Timer(int seconds, int hz) : ticks(seconds * hz) { trace = trace * 10 + 3; }
};

int main() {
    Timer t;
    return trace * 100 + t.ticks;
}
