#include <utility>
constexpr int points() {
    int a[2][2] = {{1, 2}, {3, 4}}, b[2][2] = {{5, 6}, {7, 8}};
    std::swap(a, b);
    return a[1][0] * 10 + b[0][1];
}
static_assert(points() == 72);
namespace plan {
int calls;
struct Slot {
    int id;
};
void swap(Slot& a, Slot& b) {
    ++calls;
    std::swap(a.id, b.id);
}
} // namespace plan
int main() {
    plan::Slot a[] = {{1}, {2}}, b[] = {{3}, {4}};
    std::swap(a, b);
    return points() + a[0].id * 100 + b[1].id * 10 + plan::calls;
}
