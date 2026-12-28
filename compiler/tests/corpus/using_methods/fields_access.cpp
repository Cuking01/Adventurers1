struct Hidden {
  protected:
    int x = 5;
    mutable int calls = 0;
};
class Exposed : private Hidden {
  public:
    using Hidden::x, Hidden::calls;
    constexpr int get() const { return x; }
};
struct Prefix {
    int x = 30;
};
struct Line : Prefix, Exposed {
    using Exposed::x;
    constexpr int both() const { return x + Prefix::x; }
    int repeat() const {
        auto tick = [this] { return ++calls + x; };
        int a = tick();
        return a * 10 + tick();
    }
};
static_assert(Line{}.both() == 35);
int main() {
    Line a;
    a.x = 8;
    const Line& b = a;
    b.calls = 1;
    int n = b.repeat();
    return n + b.get() + b.Prefix::x;
}
