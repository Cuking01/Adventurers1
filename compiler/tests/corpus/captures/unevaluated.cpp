struct Locked {
    int value;
    int entries[2];
    Locked() : value(3), entries{} {}
    Locked(const Locked&) = delete;
};

int main() {
    Locked block;
    auto size = [=] {
        decltype(block.value) width = sizeof(block.entries) / sizeof(int);
        return width;
    };
    auto empty = [] {
        auto nested = [] { return sizeof(block.entries) / sizeof(int); };
        return nested();
    };
    return size() * 10 + empty();
}
