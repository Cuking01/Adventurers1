#include <type_traits>

enum class Choice : unsigned;
enum Slot : int;

static_assert(std::is_enum_v<Choice> && std::is_enum_v<Slot>);
static_assert(std::is_same_v<std::underlying_type_t<const Choice>, unsigned>);
static_assert(std::is_same_v<std::underlying_type_t<Slot>, int>);
static_assert(sizeof(Choice) == sizeof(unsigned));

struct Packet {
    Choice command;
    Slot location;
};

constexpr Packet request{Choice{45u}, Slot{-3}};
constexpr int score(Packet p) {
    return int(p.command) + p.location;
}
static_assert(score(request) == 42);
int main() {
    return score(request);
}
