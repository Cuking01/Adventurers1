#include <new>
#include <type_traits>

int created;
int trace;
struct Step {
    int order;
    Step() : order(++created) {}
    ~Step() { trace = 10 * trace + order; }
};
using Steps = Step[3];
using Row = int[4];
using Grid = Row[2];
template <class T> auto allocate() {
    return new T{};
}

static_assert(std::is_same_v<decltype(new Row), int*>);
static_assert(std::is_same_v<decltype(new Grid), Row*>);
static_assert(std::is_same_v<decltype(new Steps), Step*>);

int main() {
    auto steps = new Steps;
    if (created != 3 || steps[2].order != 3) return -1;
    delete[] steps;
    auto grid = allocate<Grid>();
    grid[1][2] = 9;
    auto row = new Row{1, 2, 3};
    int result = trace + row[3] + grid[0][2] + grid[1][2] * row[2];
    delete[] row;
    delete[] grid;
    return result;
}
