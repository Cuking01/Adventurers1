class Score {
    int n = 3;
    template<class T> int weight(T x) const { return int(x) * n; }
public:
    template<class T> int add(T amount) { return n += int(amount); }
    template<int Multiplier> int scaled() const { return Multiplier * n; }
    template<class T> int result(T x) const { return weight(x) + scaled<2>(); }
    template<class T> static T cast(int value) { return static_cast<T>(value); }
};
int main() {
    Score score;
    int before = score.scaled<2>();
    int after = score.add(4.7);
    return score.result(2) * 100 + int(Score::cast<double>(before)) * 10 + after;
}
