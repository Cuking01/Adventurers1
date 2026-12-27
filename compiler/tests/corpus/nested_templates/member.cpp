struct Unit {
    template <class T> struct Box {
        T value;
        T read() const { return value; }
    };
    Box<int> slow;
    Box<double> fast;
};
int main() {
    Unit u{{6}, {2.5}};
    Unit::Box<int> count{4};
    return u.slow.read() * 100 + int(u.fast.read() * 10) + count.read();
}
