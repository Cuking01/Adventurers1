template <class T> constexpr int twice(T v) {
    struct Score;
    struct Score {
        T value;
        constexpr int get() const { return 2 * value; }
    } score{v};
    return score.get();
}

static_assert(twice(20) == 40);
static_assert(twice(true) == 2);

auto base = [] {
    struct Value {
        int n;
    };
    return Value{20}.n;
};
struct Value {
    int points;
};
int main() {
    Value item{base()};
    {
        struct Value {
            bool flag;
        };
        Value bonus{true};
        return twice(item.points) + twice(bonus.flag);
    }
}
