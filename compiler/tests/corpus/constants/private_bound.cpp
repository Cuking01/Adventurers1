template <int N> struct Slot {
    int value[N];
};
class Item {
    static constexpr int width = 5;
    using Row = Slot<width>;
    int v[width]{1, 2, 3, 4, 5};

  public:
    int read() const {
        constexpr int end = width - 1;
        Row row{};
        row.value[end] = v[end];
        return row.value[end];
    }
};
int main() {
    return Item{}.read();
}
