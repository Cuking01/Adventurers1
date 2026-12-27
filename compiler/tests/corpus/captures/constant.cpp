int main() {
    constexpr int scale = 4;
    auto direct = [scale] { return scale; };
    auto indirect = [] { return scale; };
    auto nested = [=] {
        auto read = [&scale] { return scale; };
        return read();
    };
    return direct() * 100 + indirect() * 10 + nested();
}
