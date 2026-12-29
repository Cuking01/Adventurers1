#include <algorithm>
#include <iterator>

struct Step {
    using value_type = int;
    using reference = int&;
    using pointer = int*;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::forward_iterator_tag;
    int* p = nullptr;
    int& operator*() const { return *p; }
    Step& operator++() { ++p; return *this; }
    Step operator++(int) { Step tmp = *this; ++p; return tmp; }
    bool operator==(const Step& b) const { return p == b.p; }
    bool operator!=(const Step& b) const { return p != b.p; }
};
int main() {
    int a[8]{};
    int checks = 0;
    for (int n = 0; n <= 5; ++n) {
        Step last{a + n};
        for (int k = 0; k <= n; ++k) {
            for (int i = 0; i < n; ++i) a[i] = i;
            auto r = std::rotate(Step{a}, Step{a + k}, last);
            if (r.p != a + (n - k)) return -1;
            for (int i = 0; i < n; ++i)
                if (a[i] != (i + k) % n) return -2;
            ++checks;
        }
    }
    for (int i = 0; i < 8; ++i) a[i] = i;
    auto shifted = std::shift_right(Step{a}, Step{a + 8}, 3);
    if (shifted.p != a + 3) return -3;
    for (int i = 3; i < 8; ++i)
        if (a[i] != i - 3) return -4;
    return checks;
}
