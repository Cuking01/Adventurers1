template <class T> class Score {
    T bonus = 4;
    int read(T n) const { return int(n) + 1; }

  public:
    int test(T n) const { return read(n); }
};
template <> int Score<int>::read(int n) const {
    return n + bonus;
}
int main() {
    return Score<int>{}.test(4);
}
