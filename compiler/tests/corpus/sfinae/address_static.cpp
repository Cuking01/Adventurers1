#include <type_traits>

template <class T, class = void> struct Available : std::false_type {};
template <class T> struct Available<T, std::void_t<decltype(&T::read)>> : std::true_type {};

struct Reader {
    static constexpr int read(int n) { return n + 2; }
};
struct Left : Reader {};
struct Right : Reader {};
struct Shared : Left, Right {};
struct Hidden : private Reader {};
struct Overloaded {
    static int read();
    static int read(int);
};
struct Deleted {
    static int read() = delete;
};
class Secret {
    static int read();
};
struct Value {
    static int read;
};
struct Private : private Value {};
struct Field {
    int read;
};
struct Collision : Field, Value {};
struct Collision2 : Value, Reader {};
struct Shadow : Value {
    int read;
};

static_assert(Available<Left>::value && Available<Shared>::value);
static_assert(!Available<Hidden>::value && !Available<Overloaded>::value);
static_assert(!Available<Secret>::value && !Available<Deleted>::value);
static_assert(Available<Value>::value && !Available<Private>::value);
static_assert(!Available<Collision>::value && !Available<Collision2>::value);
static_assert(std::is_same_v<decltype(&Shadow::read), int Shadow::*>);
constexpr auto evaluate = &Shared::read;
static_assert(evaluate(13) == 15);
int main() {
    auto read = &Left::read;
    return read(8) + evaluate(2);
}
