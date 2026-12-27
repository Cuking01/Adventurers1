struct Score {
    int points;
    int turns;
};

Score measure(int& calls) {
    ++calls;
    return {6, 3};
}

int main() {
    int calls = 0;
    auto [points, turns] = measure(calls);
    points += turns;
    return calls * 100 + points * 10 + turns;
}
