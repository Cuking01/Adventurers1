#include <span>

template<class View>
int window(View view) {
    auto part = view.template subspan<1, 2>();
    return part.front() * 10 + part.back();
}

int main() {
    const char code[] = "heal";
    std::span<const char> text(code);
    if (text.size() != 5 || text.back() != 0) return -1;
    int data[] = {1, 3, 5, 7};
    std::span<int> values = data;
    std::span<const int, 4> all(values);
    values.first<3>().back() = 8;
    return window(all) + text.front();
}
