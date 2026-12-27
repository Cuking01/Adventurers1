#include <optional>

struct Entry {
    int* value;
    int stride;
    Entry(int& target, int factor, int delta) : value(&target), stride(factor) {
        *value += delta;
    }
    void step() { *value += stride; }
};

int main() {
    int mark = 5;
    auto a = std::make_optional<Entry>(mark, 3, 2);
    a->step();
    if (mark != 10) return -1;
    a.emplace(mark, 1, 5).step();
    if (mark != 16) return -2;
    auto b = std::make_optional(mark);
    *b += 6;
    if (mark != 16 || *b != 22) return -3;
    auto c = std::make_optional<unsigned>(4);
    auto empty_value = std::make_optional<int>();
    if (!empty_value || *empty_value != 0) return -4;
    auto word = std::make_optional("ice");
    return (*word)[1] + *b + *c;
}
