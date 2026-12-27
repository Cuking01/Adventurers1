#include <functional>
#include <utility>

int score(const char* text) { return text[0] + text[1]; }

int main() {
    char name[] = "hp";
    auto entry = std::make_pair(score, name);
    name[0] = 'm';
    return std::invoke(entry.first, entry.second);
}
