#include <type_traits>
struct Node {
    int k;
    int score() const { return k; }
};
enum class Action : int { none };
using Method = int (Node::*)() const;
using Free = int(int);
static_assert(std::is_scalar_v<int*> && std::is_scalar_v<Method> && std::is_scalar_v<Action>);
static_assert(std::is_scalar_v<int Node::*> && std::is_scalar_v<decltype(nullptr)>);
static_assert(!std::is_scalar_v<Node> && !std::is_scalar_v<int&>);
static_assert(!std::is_object_v<Free> && !std::is_object_v<void> && !std::is_object_v<Node&&>);
static_assert(std::is_object_v<const int[2]> && std::is_object_v<Node>);
static_assert(std::is_compound_v<Node&> && std::is_compound_v<Free> && !std::is_compound_v<double>);
int main() {
    return std::is_scalar_v<Free*> + std::is_scalar_v<const int>;
}
