class Secret {
    int code = 18;
    friend struct Decoder;
    friend int reveal(const Secret&);
    friend int operator+(const Secret& a, const Secret& b) {
        return a.code + b.code;
    }
};
struct Decoder {
    static int square(const Secret& s) { return s.code * s.code; }
};
int reveal(const Secret& s) {
    auto read = [&s]() { return s.code; };
    return read();
}
int main() {
    Secret a, b;
    return reveal(a) + (a + b) + Decoder::square(b);
}
