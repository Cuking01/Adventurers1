#include <utility>
struct Task {
    int value;
};
template <class T> constexpr auto&& data(T&& task) {
    return std::forward<T>(task).value;
}
constexpr int run() {
    Task task{3};
    int& a = data(task);
    int&& b = data(std::move(task));
    a += 4;
    ++b;
    return task.value;
}
static_assert(data(Task{6}) == 6);
static_assert(run() == 8);
int main() {
    return run();
}
