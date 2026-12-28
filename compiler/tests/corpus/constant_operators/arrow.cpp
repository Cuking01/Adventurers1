struct Item {
    int hp;
    constexpr int read() const { return hp; }
};
struct Slot {
    Item* object;
    int* visits;
    constexpr Item* operator->() const {
        ++*visits;
        return object;
    }
};
struct Offset {
    int other;
};
struct Proxy : Offset, Slot {};
struct View {
    Slot slot;
    constexpr Slot& operator->() & {
        ++*slot.visits;
        return slot;
    }
    constexpr Slot operator->() && {
        *slot.visits += 2;
        return slot;
    }
};

constexpr int read() {
    Item data[] = {{1}, {8}};
    int visits = 0;
    View view{{data + 1, &visits}};
    view->hp += 3;
    int last = View {
        view.slot
    } -> read();
    Proxy derived{{1}, {data, &visits}};
    derived->hp = 4;
    auto width = sizeof(view->hp);
    return last * 100 + visits * 10 + data->hp + (width > 0);
}
static_assert(read() == 1165);
int main() {
    return read();
}
