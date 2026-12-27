int order = 0;

struct Score {
    int operator()(int value) const {
        order = order * 10 + 3;
        return value * 2;
    }
};

template<class Fn>
Fn& select(Fn& rule) {
    order = order * 10 + 1;
    return rule;
}

int sample() {
    order = order * 10 + 2;
    return 4;
}

int main() {
    Score rule;
    int result = select(rule)(sample());
    return order * 10 + result;
}
