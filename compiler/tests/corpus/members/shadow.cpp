namespace inventory {
template<class T> int count(T value) { return value + 10; }
template<class T> int weight(T value) { return value * 2; }
int cost = 99;

struct View {
    int count;
    int cost;
    int weight(int n) const { return n + cost; }
    int compare(const View& other) const {
        return count < other.count ? weight(count) : inventory::count(cost);
    }
};
struct Selection : View {
    int score() const { return count + weight(cost); }
};
}
int main() {
    inventory::View a{2, 3}, b{4, 5};
    inventory::Selection c{{7, 8}};
    return a.compare(b) + b.compare(a) + c.score() + inventory::weight(1);
}

namespace inventory {
class Token {
public:
    Token() = default;
    template<class T> Token(T*) {}
    void swap(Token&) {}
};
int use() {
    Token a, b;
    a.swap(b);
    return 0;
}
}
