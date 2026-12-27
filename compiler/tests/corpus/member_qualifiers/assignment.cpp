int trace;
struct Sink {
    int operator=(int n) & { return n; }
    int operator=(int n) && {
        trace = trace * 10 + 3;
        return n + 1;
    }
};

Sink output;

Sink&& destination() {
    trace = trace * 10 + 2;
    return static_cast<Sink&&>(output);
}

int source() {
    trace = trace * 10 + 1;
    return 4;
}

int main() {
    int result = (destination() = source());
    return 10 * trace + result;
}
