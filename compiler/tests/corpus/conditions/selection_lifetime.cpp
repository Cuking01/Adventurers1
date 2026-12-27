int trace = 0;

struct Marker {
    int digit;
    ~Marker() { trace = trace * 10 + digit; }
    explicit operator bool() const { return digit != 0; }
};

int select(int n) {
    if (Marker init{1}; Marker gate{n}) {
        Marker body{3};
        return init.digit + gate.digit;
    } else {
        Marker body{4};
        return init.digit;
    }
}

int main() {
    int result = select(2);
    if (trace != 321) return -1;
    trace = 0;
    result += select(0);
    if (trace != 401) return -2;
    trace = 0;
    for (int i = 1; i < 4; ++i) {
        switch (Marker init{i}; int tag = init.digit) {
        case 1:
            continue;
        case 2:
            break;
        default:
            result += tag;
        }
    }
    return result * 1000 + trace;
}
