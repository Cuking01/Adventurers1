struct Segment {
    int origin, target;
};
constexpr Segment reverse(Segment x) {
    return Segment{x.target, x.origin};
}
constexpr Segment path(int n) {
    Segment current{2, n};
    Segment copy{};
    copy = current;
    current = reverse(copy);
    ++copy.target;
    return current;
}
static_assert(path(5).origin == 5 && path(5).target == 2);
int main() {
    auto result = path(4);
    return result.origin * 10 + result.target;
}
