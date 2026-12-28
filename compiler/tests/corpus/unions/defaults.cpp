int count;
int counter() {
    return ++count;
}
union Choice {
    double scalar;
    int index = counter();
};
union Score {
    int id = counter();
    double weight;
    Score() {}
    Score(int n) : id(n) {}
    explicit Score(double w) : weight(w) {}
};
int main() {
    Choice a;
    Choice b{};
    Choice c{3.5};
    Score first;
    Score second{5};
    Score third(2.5);
    Score last = third;
    return count * 1000 + a.index * 100 + b.index * 10 + int(c.scalar * 2) + first.id + second.id +
           int(last.weight * 4);
}
