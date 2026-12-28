#include <concepts>

struct Track {
    int& value;
    const int& step;
};
static int state[] = {1, 2};
constexpr Track tracks[] = {{state[0], 2}, {state[1], 3}};
constexpr auto observe(int& n) {
    return [&n] { return n; };
}
static constexpr auto other = observe(state[1]);
constexpr std::integral auto weights(std::integral auto x) {
    int rows[][2] = {1, 10, x};
    return rows[0][1] * rows[1][0];
}
static_assert(weights(4) == 40);

int update(int index) {
    const std::same_as<Track> auto& t = tracks[index];
    t.value += t.step;
    return weights(tracks[0].value) + other();
}
