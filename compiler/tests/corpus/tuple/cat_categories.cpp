#include <tuple>

struct Probe {
    int tag = 0;
    Probe() = default;
    Probe(Probe& from) : tag(from.tag ? from.tag : 1) {}
    Probe(const Probe& from) : tag(from.tag ? from.tag : 2) {}
    Probe(Probe&& from) : tag(from.tag ? from.tag : 3) {}
    Probe(const Probe&& from) : tag(from.tag ? from.tag : 4) {}
};

int main() {
    std::tuple<Probe> a, b;
    const std::tuple<Probe> c{}, d{};
    auto result = std::tuple_cat(a, c, std::move(b), std::move(d));
    return std::get<0>(result).tag * 1000 + std::get<1>(result).tag * 100 + std::get<2>(result).tag * 10 +
           std::get<3>(result).tag;
}
