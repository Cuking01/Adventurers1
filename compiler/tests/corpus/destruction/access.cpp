#include <type_traits>

int trace;
struct Root {
  protected:
    ~Root() { trace = trace * 10 + 3; }
};
struct Marker {
  protected:
    ~Marker() = default;
};
struct Open : Marker {};
struct Batch;
struct Item {
    int n;
    friend struct Batch;
    static void run();
  private:
    ~Item() { trace = trace * 10 + n; }
};
struct Batch : Root, Marker {
    Item items[2];
    Batch() {
        items[0].n = 1;
        items[1].n = 2;
    }
};
struct Owner { Batch b; };
struct OutOfLine : Marker {
    ~OutOfLine();
};
OutOfLine::~OutOfLine() = default;

static_assert(std::is_destructible_v<Batch>);
static_assert(!std::is_destructible_v<Item>);
static_assert(std::is_trivially_destructible_v<Open>);
static_assert(!std::is_trivially_destructible_v<OutOfLine>);

void Item::run() {
    { Owner o; }
    Item self{4};
}

int main() {
    Open x;
    OutOfLine y;
    { Owner o; }
    if (trace != 213) return -1;
    Item::run();
    return trace;
}
