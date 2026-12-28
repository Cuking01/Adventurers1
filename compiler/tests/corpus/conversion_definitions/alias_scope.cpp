namespace rules {
struct Score {
    using Count = int;
    int n;
    operator Count() const;
};
} // namespace rules
::rules::Score::operator Count() const {
    return n + 2;
}
int main() {
    return rules::Score{4};
}
