#include <iterator>
constexpr int check() {
    int data[] = {3, 4, 5};
    auto first = std::make_reverse_iterator(std::rend(data));
    *first += 1;
    auto second = first;
    ++second;
    return *first * 100 + *second * 10 + data[0];
}
static_assert(check() == 444);
int main() {
    return check();
}
