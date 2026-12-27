template <class T> auto score(T item) -> decltype(item.score());
template <class T> auto score(T item) -> decltype(item.weight());

struct Score {
    int score() const { return 14; }
};

struct Weight {
    int weight() const { return 3; }
};

using Number = decltype(score(Score{}));

template <class U> auto score(U v) -> decltype(v.weight()) {
    return v.weight();
}
template <class U> auto score(U v) -> decltype(v.score()) {
    return v.score();
}

int main() {
    Number n = score(Weight{});
    return n * 10 + score(Score{});
}
