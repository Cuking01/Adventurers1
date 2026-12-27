struct Left {
    int n;
};
struct Right {
    int n;
};
struct Item : Left, Right {
    int amount;
};
constexpr int sum() {
    Item team[] = {{{1}, {2}, 5}, {{3}, {4}, 7}, {{5}, {6}, 11}};
    const Right* p = team + 1;
    const Item* view = static_cast<const Item*>(p);
    return view->amount + int(view == team + 1);
}
static_assert(sum() == 8);
int main() {
    return sum();
}
