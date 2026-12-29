#include <algorithm>
#include <iterator>
#include <vector>

struct Cursor {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::input_iterator_tag;
    using pointer = int*;
    using reference = int&;
    int** current;
    int& operator*() const { return **current; }
    Cursor& operator++() { ++*current; return *this; }
    void operator++(int) { ++*current; }
    bool operator==(int* end) const { return *current == end; }
};

int main() {
    int data[] = {2, 2, 5, 7, 7, 2, 4};
    int* position = data;
    std::vector<int> values;
    auto out = std::ranges::unique_copy(Cursor{&position}, data + 7, std::back_inserter(values));
    if (position != data + 7 || !(out.in == position) || values.size() != 5) return -1;
    return values[0] + values[1] + values[2] + values[3] + values[4];
}
