#include <optional>
#include <utility>

int live, released;
struct Handle {
    int key;
    explicit Handle(int n) : key(n) { ++live; }
    Handle(const Handle&) = delete;
    Handle(Handle&& other) : key(other.key) {
        ++live;
        other.key = 0;
    }
    ~Handle() {
        released += key;
        --live;
    }
};

int main() {
    {
        std::optional<Handle> item(std::in_place, 7);
        Handle backup(4);
        auto first = std::move(item).value_or(std::move(backup));
        if (!item || item->key || backup.key != 4 || first.key != 7 || live != 3) return -1;
        item.reset();
        auto second = std::move(item).value_or(std::move(backup));
        if (backup.key || second.key != 4 || live != 3) return -2;
        item.emplace(8);
        Handle third = std::move(item).value();
        if (!item || item->key || third.key != 8) return -3;
        item.emplace(3);
        Handle fourth = *std::move(item);
        if (!item || item->key || fourth.key != 3 || released) return -4;
    }
    return live ? -5 : released;
}
