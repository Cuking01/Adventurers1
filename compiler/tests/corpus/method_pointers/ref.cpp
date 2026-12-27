#include <utility>
struct Choice {
    int pick() & { return 1; }
    int pick() const& { return 2; }
    int pick() && { return 3; }
    int pick() const&& { return 4; }
};
int main() {
    int (Choice::*a)()& = &Choice::pick;
    int (Choice::*b)() const& = &Choice::pick;
    int (Choice::*c)()&& = &Choice::pick;
    int (Choice::*d)() const&& = &Choice::pick;
    Choice receiver;
    const Choice fixed;
    return (receiver.*a)() * 1000 + (fixed.*b)() * 100 + (Choice{}.*c)() * 10 + (std::move(fixed).*d)();
}
