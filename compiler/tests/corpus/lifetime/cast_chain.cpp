int live;

struct Base {
    int id;
};
struct Holder : Base {
    Holder(int n) : Base{n} { ++live; }
    ~Holder() { --live; }
};

int test(bool yes) {
    const auto& base = yes ? static_cast<const Base&>(Holder{8}) : static_cast<const Base&>(Holder{9});
    if (live != 1) return -1;
    const auto& other = const_cast<const Holder&&>(Holder{12});
    if (live != 2) return -2;
    // Pointer indirection ends the lifetime-extending expression. Observe
    // the destructor count without reading through the expired reference.
    const auto& indirect = (&static_cast<const Holder&>(Holder{7}))->id;
    if (live != 2) return -3;
    return base.id + other.id;
}

int main() {
    int left = test(true);
    int right = test(false);
    return live ? -4 : left + right;
}
