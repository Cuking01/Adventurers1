struct Counter {
    int value = 3;
    int next() { return ++value; }
};
struct Owner : private Counter {
    int base() const { return value; }
    using Counter::next;
    friend struct Inspector;
};
struct Child : Owner {};
struct Inspector {
    int read(const Child& child) const {
        const Counter& ref = child;
        const Counter* ptr = &child;
        return ref.value + ptr->value;
    }
};
int main() {
    Child c;
    int x = c.next();
    return x * 100 + c.base() * 10 + Inspector{}.read(c);
}
