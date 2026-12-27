#include <initializer_list>

int main() {
    auto many = {2, 4, 7};
    auto single = {5};
    auto scalar{6};
    if (many.size() != 3 || single.size() != 1) return -1;
    return many.begin()[2] * 100 + *single.begin() * 10 + scalar;
}
