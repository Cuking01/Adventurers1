#include <type_traits>
enum class Intent : unsigned { run = 3, wait = 0 };
enum class ClassId { first = -2 };
enum Note : int { low = 1 };
static_assert(std::is_enum_v<Intent> && std::is_enum_v<const Note>);
static_assert(!std::is_enum_v<Intent&> && !std::is_enum_v<unsigned>);
static_assert(std::is_same_v<std::underlying_type_t<Intent>, unsigned>);
static_assert(std::is_same_v<typename std::underlying_type<const ClassId>::type, int>);
static_assert(std::is_same_v<std::underlying_type_t<Note>, int>);
template <class T> constexpr auto code(T n) {
    if constexpr (std::is_enum_v<T>)
        return static_cast<std::underlying_type_t<T>>(n);
    else
        return n;
}
int main() {
    return int(code(Intent::run)) + code(ClassId::first) + code(12);
}
