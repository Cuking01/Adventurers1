struct View {
    const int* const& value;
};

constexpr const int* const& alias(int*& source) { return source; }

constexpr int update(const int* const& view, int*& source, int* replacement) {
    source = replacement;
    return *view;
}

constexpr int check(int n) {
    int x = 1;
    int* p = &x;
    const int* const& local = p;
    const int* const& braced{p};
    auto& returned = alias(p);
    View field{p};
    int observed = update(p, p, &n);
    if (*local != n || *braced != n || *returned != n || *field.value != n) return 1;
    p = &x;
    if (*local != 1 || *braced != 1 || *returned != 1 || *field.value != 1) return 2;
    return observed;
}
static_assert(check(6) == 6);
int main() { return check(42); }
