namespace game {
template <class T> struct Inventory {
    T slots[3];
};
} // namespace game
int main() {
    using Box = game::Inventory<int>;
    int(game::Inventory<int>::*items)[3] = &Box::slots;
    Box b{{7, 8, 9}};
    auto& x = b.*items;
    x[1] += 10;
    auto Box::*other = items;
    return (b.*other)[1] + (b.*items)[2];
}
