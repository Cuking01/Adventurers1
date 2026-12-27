namespace first {
constexpr int weigh(int) {
    return 1;
}
} // namespace first
namespace second {
constexpr int weigh(double) {
    return 2;
}
} // namespace second
namespace policy {
using first::weigh, second::weigh;
}
namespace policy {
constexpr int run() {
    return weigh(2) * 10 + weigh(2.0);
}
} // namespace policy
namespace view {
using policy::weigh;
}
static_assert(policy::run() == 12);
constexpr int (*integer)(int) = view::weigh;
static_assert(integer(5) == 1);
int main() {
    using first::weigh, second::weigh;
    int (*real)(double) = &policy::weigh;
    return integer(1) * 1000 + real(1.0) * 100 + weigh(3) * 10 + weigh(4.0);
}
