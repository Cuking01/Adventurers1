template <class T = int> struct Rate;
template <> struct Rate<>;
using Default = Rate<>;

template <> struct Rate<int> {
    static constexpr int scale = 5;
};
template <class T> struct Rate {
    static constexpr int scale = 3;
};

static_assert(Default::scale == 5);
int main() {
    return Rate<double>::scale * 10 + Default::scale;
}
