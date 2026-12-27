int left[] = {1, 2, 3};
int right[] = {4, 5, 6};
struct Span {
    int* first;
    int* last;
};
constexpr Span ranges[] = {{left, left + 3}, {right, right + 3}};
constexpr auto slot = ranges[1].last - 2;
static_assert(slot == &right[1] && ranges[0].first != ranges[1].first);
static_assert(ranges[0].last - ranges[0].first == 3);
int main() {
    *slot += *ranges[0].first;
    return right[1] + *ranges[1].first;
}
