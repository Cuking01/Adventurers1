namespace base {
int rank(double) {
    return 10;
}
} // namespace base
using base::rank;

namespace tactics {
using base::rank;
template <class T> int first(T value) {
    return rank(value);
}
} // namespace tactics

namespace base {
int rank(int) {
    return 2;
}
} // namespace base

namespace tactics {
using base::rank;
} // namespace tactics

namespace direct {
template <class T> int first(T value) {
    return rank(value);
}
using base::rank;
} // namespace direct

namespace nested {
namespace extra {
int rank(int) {
    return 1;
}
} // namespace extra
template <class T> int first(T value) {
    return rank(value);
}
using namespace extra;
} // namespace nested

int main() {
    return tactics::first(1) + direct::first(1) + nested::first(1) + rank(1) + tactics::rank(1);
}
