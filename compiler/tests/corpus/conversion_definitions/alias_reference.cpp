struct Score {
    using Count = int;
    int points;
    operator Count&();
    operator const Count&() const;
};
Score::operator Count&() {
    return points;
}
Score::operator const Count&() const {
    return points;
}
int main() {
    Score score{3};
    int& write = score;
    write += 2;
    const Score& report = score;
    const int& read = report;
    return read;
}
