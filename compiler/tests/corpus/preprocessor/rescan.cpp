#include <string_view>

int pick(int value) { return value * 10; }

#define pick(x) x
#define ROUTE pick
#define ID(x) x
#define RAW(...) #__VA_ARGS__
#define SPELL(...) RAW(__VA_ARGS__)
#define X 42
#define EMPTY()
#define EXPR(x) a x+b
#define CAT(a, b) a ## b

int main() {
    if (std::string_view(SPELL((X+X)*ID( X ))) != "(42+42)*42") return -1;
    if (std::string_view(SPELL(left EMPTY()+right)) != "left +right") return -2;
    if (std::string_view(SPELL(EXPR())) != "a +b") return -3;
    if (std::string_view(SPELL(+CAT(,X))) != "+42") return -4;
    // The first pick left behind by the outer invocation names the function.
    int real = pick(pick)(4);
    int expanded = pick(pick(4));
    int resumed = ID(ROUTE)(14);
    return real * 100 + expanded * 10 + resumed;
}
