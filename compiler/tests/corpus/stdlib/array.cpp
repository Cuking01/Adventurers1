#include <array>

int inspect(const std::array<int, 4>& values) {
    if (values.empty() || values.size() != 4) return -1;
    if (values.begin() != values.data() || values.cend() != values.end()) return -2;
    int sum = 0;
    for (auto p = values.cbegin(); p != values.cend(); ++p) sum += *p;
    return sum * 1000 + values.front() * 100 + values[1] * 10 + values.back();
}

int main() {
    std::array<int, 4> values{4, 6, 3, 2};
    int old = inspect(values);
    values.fill(1);
    values.front() = 8;
    values[1] = 5;
    *(values.data() + 2) = 0;
    values.back() = 9;
    return old * 100 + inspect(values);
}
