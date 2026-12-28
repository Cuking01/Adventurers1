struct Field {
    int n;
    constexpr Field(int v) : n(v) {}
    template <class T> constexpr Field(T& source) : n(source.n + 7) {}
};

struct Packet {
    Field field;
};

constexpr int run() {
    Packet original{Field{5}};
    Packet clone = original;
    Field selected = original.field;
    return clone.field.n + selected.n;
}

static_assert(run() == 17);
int main() {
    return run();
}
