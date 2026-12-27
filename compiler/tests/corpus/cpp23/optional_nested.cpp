#include <optional>

int main() {
    std::optional<int> input(0);
    int calls = 0;
    auto find = [&](int n) {
        ++calls;
        if (n == 0) return std::optional<int>();
        return std::optional<int>(12);
    };
    auto mapped = input.transform(find);
    auto flat = input.and_then(find);
    if (!mapped || *mapped || flat || calls != 2) return -1;
    input.reset();
    auto absent = input.transform(find);
    if (absent || calls != 2) return -2;
    input.emplace(9);
    auto present = input.transform(find);
    int found = input.and_then(find).value();
    return **present + found + calls;
}
