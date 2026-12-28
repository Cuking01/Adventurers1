struct Score {
    using Weight = double;
    int points;
    operator Weight() const&;
    operator Weight() &&;
};
Score::operator Weight() const& {
    return points;
}
Score::operator Weight() && {
    return points + 3;
}
int main() {
    Score a{5};
    return int(Score{2}) + int(a);
}
