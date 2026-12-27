#include <initializer_list>

int digits(std::initializer_list<int> values) {
    int result = 0;
    for (const int* p = values.begin(); p != values.end(); ++p)
        result = result * 10 + *p;
    return result;
}

int main() {
    std::initializer_list<int> empty;
    if (empty.size() != 0 || empty.begin() != empty.end()) return -1;
    if (digits({}) != 0) return -2;
    std::initializer_list<int> source{1, 4, 9};
    auto copy = source;
    if (copy.begin() != source.begin()) return -3;
    return digits(copy) * 100 + digits({3, 5});
}
