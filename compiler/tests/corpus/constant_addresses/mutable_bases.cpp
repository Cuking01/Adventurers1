struct Input {
    int n;
};
struct Output {
    int result;
};
struct Task : Input, Output {
    int bonus;
};
Task tasks[2] = {{{1}, {2}, 3}, {{4}, {5}, 6}};
constexpr Output* out = &tasks[1];
constexpr Task* item = static_cast<Task*>(out);
static_assert(out == static_cast<Output*>(&tasks[1]));
int main() {
    out->result = item->n + item->bonus;
    return tasks[1].result + int(item - tasks);
}
