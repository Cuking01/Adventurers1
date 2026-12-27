namespace group {
namespace {
constexpr int seed = 4;
}
} // namespace group
namespace group {
namespace {
constexpr int first() {
    return seed + 1;
}
} // namespace
} // namespace group
namespace group {
constexpr int second() {
    return first() + seed;
}
} // namespace group
static_assert(group::second() == 9);
int main() {
    return group::first() + group::second();
}
