int clicks;
int first() {
    return ++clicks;
}
const int n = first();
const int m = 7;
constexpr auto p = &n;
constexpr auto q = &m;
static_assert(p != q && *q == 7);
int main() {
    return *p + *q + clicks;
}
