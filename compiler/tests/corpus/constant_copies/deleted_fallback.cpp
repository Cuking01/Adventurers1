struct Tag {
    int value;
    constexpr Tag(int n) : value(n) {}
    Tag(const Tag&) = delete;
    template <class T> constexpr Tag(T& source) : value(source.value + 1) {}
};

constexpr int read(Tag tag) {
    return tag.value;
}
constexpr int test() {
    Tag original{6};
    Tag local = original;
    return read(local);
}

static_assert(test() == 8);
int main() {
    return test();
}
