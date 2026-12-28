struct Tag {};
struct Other {};
struct Parent : Tag {};
struct Value : Parent, Other { int n; };
struct Holder : Tag { Tag field; int n; };
struct Left : Tag {};
struct Right : Tag {};
struct Pair : Left, Right { int n; };
constexpr Value items[] = {{{}, {}, 42}, {{}, {}, 17}};
constexpr const Tag* base = &items[1];
static_assert(static_cast<const Value*>(base)->n == 17);
constexpr Holder h{{}, {}, 23};
constexpr Holder copy = h;
static_assert(copy.n == 23);
constexpr Pair pair{{}, {}, 9};
constexpr Pair pairCopy = pair;
static_assert(pairCopy.n == 9);
constexpr int test() {
    Value a = items[0];
    Value b = items[1];
    Tag& t = a;
    t = static_cast<Tag&>(b);
    if (a.n != 42) return -1;
    t = Tag{};
    return a.n;
}
static_assert(test() == 42);
int main() { return test() + copy.n + pairCopy.n; }
