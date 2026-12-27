#include <type_traits>
#include <utility>

struct Ticket {
    Ticket(unsigned) {}
    Ticket(int) = delete;
};
struct Hidden {
  private:
    operator int() const;
};
int issue(Ticket);
using Issue = decltype(&issue);
int score(int);
using Score = decltype(&score);
template <class F, class T, class = void> struct accepts : std::false_type {};
template <class F, class T>
struct accepts<F, T, std::void_t<decltype(std::declval<F>()(std::declval<T>()))>> : std::true_type {};
static_assert(!accepts<Issue, int>::value);
static_assert(accepts<Issue, unsigned>::value);
static_assert(!accepts<Score, Hidden>::value);

struct Box {
    Box(const Box&) = delete;
    Box(Box&&) = delete;
};
Box make();
using Factory = decltype(&make);
void take(Box);
using Take = decltype(&take);
template <class T, class = void> struct Elides : std::false_type {};
template <class T> struct Elides<T, std::void_t<decltype(take(std::declval<T>()()))>> : std::true_type {};
static_assert(Elides<Factory>::value);
static_assert(!accepts<Take, Box>::value);
int main() {
    return accepts<Score, unsigned>::value;
}
