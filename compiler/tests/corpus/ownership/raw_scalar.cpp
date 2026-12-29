#include <memory>
int main() {
    auto p = static_cast<int*>(::operator new(8 * sizeof(int)));
    std::uninitialized_fill(p, p + 8, 9);
    std::destroy(p + 1, p + 8);
    int init[] = {3, 5};
    if (std::uninitialized_copy_n(init, 2, p + 1) != p + 3) return -1;
    if (std::uninitialized_copy(init, init + 2, p + 3) != p + 5) return -2;
    if (std::uninitialized_value_construct_n(p + 5, 2) != p + 7) return -3;
    std::uninitialized_value_construct(p + 7, p + 8);
    int sum = 0;
    for (int i = 0; i < 8; ++i) sum += p[i];
    std::destroy_n(p, 8);
    ::operator delete(p);
    return sum;
}
