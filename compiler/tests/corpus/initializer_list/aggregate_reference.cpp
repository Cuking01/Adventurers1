#include <initializer_list>
int live = 0, removed = 0;
struct Note {
    int id;
    Note(int i) : id(i) { ++live; }
    Note(const Note&) = delete;
    ~Note() {
        --live;
        removed = removed * 10 + id;
    }
};
using Row = std::initializer_list<Note>;
struct Frame {
    int a;
    Row b;
};
struct Taken {
    int n;
    Taken(Row row) : n(row.begin()->id) {}
};
int sum(Row row) {
    int n = 0;
    for (auto& x : row)
        n += x.id;
    return n;
}
int main() {
    {
        const Frame& bound = Frame{1, {1, 2}};
        if (live != 2 || sum(bound.b) != 3) return -1;
        {
            const Row& second = Frame{2, {3}}.b;
            if (live != 3 || sum(second) != 3) return -2;
        }
        if (live != 2 || removed != 3) return -3;
        Taken taken{{4, 5}};
        if (live != 2 || removed != 354 || taken.n != 4) return -4;
        Frame nested{sum({6, 7}), {8}};
        if (live != 3 || removed != 35476 || nested.a != 13) return -5;
    }
    return live == 0 ? removed : -6;
}
