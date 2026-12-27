struct Values {
    int data[3];
    constexpr int* begin() & { return data; }
    constexpr int* end() & { return data + 3; }
    int* begin() && = delete;
    int* end() && = delete;
};

constexpr int total() {
    int n = 0;
    for (auto v : Values{{1, 2, 4}})
        n = 10 * n + v;
    return n;
}

static_assert(total() == 124);
int main() {
    return total();
}
