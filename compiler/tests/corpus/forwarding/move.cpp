#include <utility>

struct Stack {
    int count;
    Stack(int n) : count(n) {}
    Stack(const Stack& source) : count(source.count) {}
    Stack(Stack&& source) : count(source.count) { source.count = 0; }
};

int main() {
    Stack ready(7);
    const Stack reserve(3);
    Stack active(std::move(ready));
    Stack copy(std::move(reserve));
    return ready.count * 1000 + active.count * 100 + copy.count * 10 + reserve.count;
}
