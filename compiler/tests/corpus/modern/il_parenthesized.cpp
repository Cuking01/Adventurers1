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
int main() {
    {
        // Only inspect the live counter after the full expression. The list has expired.
        Frame parens(1, Row{1, 2});
        if (live != 0 || removed != 21 || parens.a != 1) return -1;
        Frame direct{2, Row{3, 4}};
        if (live != 2 || removed != 21 || direct.a != 2) return -2;
    }
    return live == 0 ? removed : -3;
}
