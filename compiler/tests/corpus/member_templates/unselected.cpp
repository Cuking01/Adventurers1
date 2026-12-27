struct Item {
    int n;
    int* data() { return &n; }
    const int* data() const { return &n; }
};
struct View {
    int* p;
    template<class T> View(T& x) : p(x.data()) {}
    template<class T> View(const T& x) : p(x.data()) {}
};
template<class T> int score(const T& x) { return x.n; }
int score(int x) { return x * 3; }
int main() {
    Item item{12};
    View view(item);
    return score(*view.p) + score(item);
}
