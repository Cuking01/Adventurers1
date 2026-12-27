constexpr int run() {
    int a[]{2, 3, 8};
    auto sum = [start = a, last = &a[2]] {
        auto difference = [=] { return last - start; };
        return *start + *last + int(difference());
    };
    return sum();
}
static_assert(run() == 12);
int main() {
    return run();
}
