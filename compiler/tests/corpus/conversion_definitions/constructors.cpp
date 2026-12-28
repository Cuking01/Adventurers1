int released;
template <class T> struct Score {};
template <> struct Score<int> {
    int points;
    Score(int);
    Score(const Score&);
    ~Score();
};
Score<int>::Score(int n) : points(n) {}
Score<int>::Score(const Score& other) : points(other.points + 2) {}
Score<int>::~Score() {
    released += points;
}
int main() {
    {
        Score<int> a{3};
        Score<int> b = a;
    }
    return released;
}
