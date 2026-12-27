class Gauge {
    int base = 3;
    int value() const { return base; }

  public:
    int test() {
        auto byPointer = [=]() {
            auto update = [this](int n) { return this->base += n; };
            return update(4);
        };
        auto byCopy = [*this]() mutable {
            auto adjust = [&] {
                ++base;
                return base + value();
            };
            return adjust();
        };
        int a = byPointer();
        int b = byCopy();
        return a * 100 + b * 10 + base;
    }
};
int main() {
    Gauge gauge;
    return gauge.test();
}
