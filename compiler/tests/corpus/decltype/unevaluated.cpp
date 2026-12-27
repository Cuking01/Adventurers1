int checks = 0;

int& consume(int& points) {
    ++checks;
    --points;
    return points;
}

int main() {
    int points = 9;
    decltype(consume(points)) remaining = points;
    decltype(consume(points) + 1) original = points;
    remaining -= 2;
    return checks * 100 + original * 10 + points;
}
