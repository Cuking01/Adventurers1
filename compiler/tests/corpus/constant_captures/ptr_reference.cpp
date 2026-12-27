constexpr int run() {
    int a[]{8, 5, 9};
    int* p = a;
    auto score = [&p] { return *p; };
    auto advance = [&where = p] { ++where; };
    int n = score();
    advance();
    n += score();
    auto next = advance;
    next();
    return n + *p;
}
static_assert(run() == 22);
int main() {
    return run();
}
