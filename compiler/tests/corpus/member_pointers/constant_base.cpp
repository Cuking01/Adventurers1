struct Left {
    int x;
};
struct Right {
    int y;
};
struct Result : Left, Right {
    int z;
};
constexpr int Right::*field = &Right::y;
constexpr int Result::*adjusted = field;
constexpr int Result::*absent = nullptr;
constexpr Result triple{{2}, {3}, 4};
static_assert(field == adjusted);
static_assert(triple.*adjusted == 3);
static_assert(absent != adjusted);
static_assert(triple.*field == triple.*adjusted);
int main() {
    return triple.*field + triple.*adjusted;
}
