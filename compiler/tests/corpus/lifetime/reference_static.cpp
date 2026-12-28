int live = 0;
struct Source {
    int value;
    const Source* self;
    Source(int n) : value(n), self(this) { ++live; }
    Source(const Source&) = delete;
    ~Source() { --live; }
};
struct View {
    const Source& source;
    const int& score;
};
struct Holder {
    const View& view;
};
Holder board{View{Source{4}, 8}};
int read(int n) {
    static View local{Source{n}, 3};
    static const Holder& saved = Holder{View{Source{n + 1}, 9}};
    if (live != 3) return -1;
    if (board.view.source.self != &board.view.source || local.source.self != &local.source ||
        saved.view.source.self != &saved.view.source)
        return -2;
    return board.view.source.value + board.view.score + local.source.value + local.score +
           saved.view.source.value + saved.view.score;
}
int main() {
    int first = read(5);
    return first * 100 + read(7);
}
