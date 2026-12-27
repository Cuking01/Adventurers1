int order = 0;

struct Report {
    int total = 0;
};

Report output;

Report& start() {
    order = order * 10 + 1;
    return output;
}

int sample(int value) {
    order = order * 10 + value;
    return value;
}

Report& operator<<(Report& report, int value) {
    order = order * 10 + value + 1;
    report.total += value;
    return report;
}

int main() {
    start() << sample(2) << sample(4);
    return output.total == 6 ? order : -1;
}
