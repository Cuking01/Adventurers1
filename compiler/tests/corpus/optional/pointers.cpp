#include <optional>

int main() {
    int value = 4;
    std::optional<int*> selected(nullptr);
    if (!selected || *selected != nullptr) return -1;
    std::optional<int*> reserve(&value);
    reserve.swap(selected);
    if (!reserve || *reserve != nullptr) return -2;
    **selected += 3;
    reserve.reset();
    selected.swap(reserve);
    if (selected || !reserve || *reserve != &value) return -3;
    selected.swap(reserve);
    if (reserve || !selected || **selected != 7) return -4;
    std::optional<const int> copy(**selected);
    **selected = 30;
    return *copy * 10 + value;
}
