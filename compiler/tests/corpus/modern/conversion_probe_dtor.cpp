#include <type_traits>
#include <utility>
struct View {
    int value;
};
struct Text {
    int n;
    ~Text() {}
    operator View() const { return {n}; }
};
template<class T, class = void> struct Convertible : std::false_type {};
template<class T>
struct Convertible<T, std::void_t<decltype(std::declval<T&>().operator View())>> : std::true_type {};
static_assert(Convertible<Text>::value);
int main() {
    Text text{42};
    View v = text;
    return v.value;
}
