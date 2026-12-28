int total = 0;
template <class T> class Bonus {
    T n;

  public:
    explicit Bonus(T value) : n(value) { total += n; }
    ~Bonus() { total -= n; }
};
template class Bonus<int>;
int main() {
    int score = total;
    {
        Bonus<int> bonus{3};
        score += total;
    }
    return score + total;
}
