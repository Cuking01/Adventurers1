class Meter {
    int x = 2;

public:
    Meter& gain(int x) {
        this->x += x;
        return *this;
    }

    int value() const { return x; }
};

int main() {
    Meter a;
    Meter b;
    Meter& out = a.gain(3).gain(7);
    out.gain(b.value());
    return a.value() * 100 + b.value();
}
