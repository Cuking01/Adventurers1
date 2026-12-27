#include <array>
int live = 0;
struct Item {
    int id;
    Item(int v) : id(v) { ++live; }
    Item(const Item&) = delete;
    Item(Item&& old) : id(old.id) {
        old.id = 0;
        ++live;
    }
    ~Item() { --live; }
};
int main() {
    int result = 0;
    {
        auto values = std::to_array({Item(4), Item(7), Item(2)});
        if (live != 3) return -1;
        for (auto& value : values)
            result = result * 10 + value.id;
    }
    if (live != 0) return -2;
    return result;
}
