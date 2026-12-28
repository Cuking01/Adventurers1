struct Step {
    int digit;
    int* trace;
    constexpr Step(int n, int& log) : digit(n), trace(&log) {}
    constexpr Step(const Step& source) : digit(source.digit), trace(source.trace) {
        *trace = *trace * 10 + digit;
    }
};
struct West {
    Step step;
};
struct East {
    Step step;
};
struct Route : West, East {
    Step middle[2];
    Step last;
};
constexpr int run() {
    int log = 0;
    Route source{{Step{1, log}}, {Step{2, log}}, {Step{3, log}, Step{4, log}}, Step{5, log}};
    Route copy = source;
    return log + copy.last.digit;
}

static_assert(run() == 12350);
int main() {
    return run();
}
