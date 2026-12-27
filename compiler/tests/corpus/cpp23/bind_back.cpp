#include <functional>
#include <utility>

int pack(int a, int b, int c) {
    return 100 * a + 10 * b + c;
}

struct Adjust {
    int n;
    int scale(int x) const { return x * n; }
};

int main() {
    int tens = 2;
#if defined(__cpp_lib_bind_back) || __has_include(<__adv_invoke>)
    auto tail = std::bind_back(pack, tens, 3);
    auto right = std::bind_back(&Adjust::scale, 4);
    auto increase = std::bind_back([](int factor, int& n) { n += factor; }, std::ref(tens));
#else
    // Older host libraries have no bind_back. Express the same bindings
    // directly so the unmodified platform headers remain a useful oracle.
    auto tail = [tens](int x) { return pack(x, tens, 3); };
    auto right = [](const Adjust& a) { return a.scale(4); };
    auto increase = [&](int factor) { tens += factor; };
#endif
    increase(5);
    const Adjust a{9};
    return tail(1) + right(a) + tens;
}
