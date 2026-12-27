#include <type_traits>

template <class T> constexpr auto score(int) -> decltype(&T::read, int{}) {
    return 7;
}
template <class T> constexpr int score(double) {
    return 1;
}

struct Reader {
    int read() const&;
};
struct Deleted {
    int read() = delete;
};
class Private {
    int read();
};
struct Overloaded {
    int read(int);
    int read(double);
};
struct Generic {
    template <class U> U read(U);
};
struct Mixed {
    int read();
    static int read(int);
};
struct Hidden : Overloaded {
    int read();
};
struct Inaccessible : private Reader {};
struct Remote : Reader {};
struct Left {
    int read;
};
struct Ambiguous : Reader, Left {};

static_assert(score<Reader>(0) == 7 && score<Remote>(0) == 7);
static_assert(score<Deleted>(0) == 1 && score<Private>(0) == 1);
static_assert(score<Overloaded>(0) == 1 && score<Generic>(0) == 1);
static_assert(score<Mixed>(0) == 1 && score<Hidden>(0) == 7);
static_assert(score<Inaccessible>(0) == 1 && score<Ambiguous>(0) == 1);
int main() {
    return score<Remote>(0) + score<Mixed>(0);
}
