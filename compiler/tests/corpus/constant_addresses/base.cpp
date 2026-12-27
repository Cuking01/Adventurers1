constexpr int data[]{2, 5, 8};
constexpr const int* p = data;
constexpr auto q = &data[1];
constexpr auto end = data + 3;
constexpr const int* const* pp = &p;
static_assert(*p == 2 && *q == 5 && **pp == 2 && end - data == 3 && end[-1] == 8);
int main() {
    return *p + q[1] + int(end - p) + **pp;
}
