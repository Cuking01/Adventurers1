#include <initializer_list>

int live = 0;
int removed = 0;

struct Item {
    int id;
    Item(int value) : id(value) { ++live; }
    ~Item() {
        --live;
        removed = removed * 10 + id;
    }
};

int inspect(std::initializer_list<Item> values) {
    return live * 10 + values.begin()[1].id;
}

int main() {
    {
        auto items = {Item(2), Item(7)};
        if (inspect(items) != 27 || live != 2 || removed != 0) return -1;
    }
    if (live != 0 || removed != 72) return -2;
    int result = inspect({Item(3), Item(5)});
    if (result != 25 || live != 0) return -3;
    return removed;
}
