struct Key {
    int n;
};
struct Read {
    const int& n;
};
struct Entry {
    const Key& key;
};
struct Box {
    const Entry& entry;
};
struct Borrow {
    int&& value;
};

constexpr int read(int n) {
    Read result{n + 1};
    auto copy = result;
    Read field{Key{n + 2}.n};
    const Read& via = Read{n + 3};
    Box nested{Entry{Key{n + 4}}};
    Box braces{{{n + 5}}};
    Read table[]{{1}, {2}};
    if (&result.n != &copy.n) return -1;
    return result.n + copy.n + field.n + via.n + nested.entry.key.n + braces.entry.key.n + table[0].n +
           table[1].n;
}
constexpr int move(int n) {
    Borrow original{n + 1};
    Borrow other = static_cast<Borrow&&>(original);
    other.value += 5;
    return original.value;
}
static_assert(read(1) == 25);
static_assert(move(3) == 9);
int main() {
    return read(3) * 100 + move(5);
}
