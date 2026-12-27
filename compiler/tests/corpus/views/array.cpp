#include <array>

template<class Buffer>
int inspect(const Buffer& values) {
    typename Buffer::const_iterator first = values.cbegin();
    typename Buffer::difference_type width = values.cend() - first;
    typename Buffer::value_type low = *first;
    for (auto it = first; it != values.cend(); ++it)
        if (*it < low) low = *it;
    return low * 10 + width;
}

int main() {
    std::array<int, 3> a{4, 1, 3};
    std::array<int, 3> b{6, 5, 8};
    std::array<int, 3>::reference original = b.front();
    a.swap(b);
    int result = inspect(a) + original;
    b.fill(2);
    return result + b.back() + a.max_size();
}
