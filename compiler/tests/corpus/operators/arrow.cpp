struct Item {
    int id;
    void bump(int amount) { id += amount; }
    int score() const { return 2*id; }
};
struct Handle {
    Item* item;
    Item* operator->() { return item; }
    const Item* operator->() const { return item; }
};
struct Wrapper {
    Handle ref;
    int hits;
    Handle& operator->() { ++hits; return ref; }
    const Handle& operator->() const { return ref; }
};
int main() {
    Item value{4};
    Wrapper view{{&value}, 0};
    view->bump(3);
    view->id++;
    const Wrapper& read = view;
    return read->score() + view.hits;
}
