struct Score {
    int n;
};
struct Value {
    int n;
    int* reads;
    constexpr operator Score() const {
        ++*reads;
        return {n};
    }
};
struct View {
    Score score;
    constexpr operator Score&() { return score; }
};
constexpr int run(bool test) {
    int reads = 0;
    Value a{3, &reads};
    Score b{5};
    Score x = test ? a : b;
    Score y = test ? b : a;
    if (reads != 1) return -1;
    View view{{4}};
    Score& target = test ? view : b;
    target.n += 3;
    return view.score.n * 100 + b.n * 10 + x.n + y.n;
}
static_assert(run(true) == 758);
static_assert(run(false) == 488);
int main() {
    return run(false) * 1000 + run(true);
}
