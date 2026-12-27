#include <functional>
#include <memory>
#include <type_traits>

int calls = 0;

struct Item {
    int n;
    Item* operator&() {
        ++calls;
        return nullptr;
    }
    const Item* operator&() const {
        ++calls;
        return nullptr;
    }
};

int main() {
    Item value{5};
    const Item& view = value;
    static_assert(std::is_same_v<decltype(std::addressof(view)), const Item*>);
    std::addressof(value)->n += 2;
    std::ref(value).get().n += 3;
    auto observer = std::cref(view);
    return std::addressof(view)->n + observer.get().n + calls * 100;
}
