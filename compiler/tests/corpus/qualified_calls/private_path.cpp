struct Base {
    template <class T> static int score(T v) { return v + 1; }
};
class Policy : Base {
  public:
    static int read() { return Policy::score(3) + score(4); }
};
int main() {
    return Policy::read();
}
