namespace units {
class Hero {
    int score;
    static int count;
public:
    using Points = int;
    explicit Hero(Points initial = 3);
    ~Hero();
    int add(Points value = 1);
    int add(double value) const;
    static int live();
    explicit operator bool() const;
};
}
int units::Hero::count = 5;
units::Hero::Hero(Points initial) : score(initial) { ++count; }
units::Hero::~Hero() { --count; }
int units::Hero::add(Points delta) { return score += delta; }
int units::Hero::add(double delta) const { return score + int(delta * 10); }
int units::Hero::live() { return count; }
units::Hero::operator bool() const { return score > 0; }

int main() {
    int result;
    {
        units::Hero h;
        const units::Hero k(10);
        if (!h) return -1;
        result = 1000 * h.add() + 100 * k.add(0.5) + units::Hero::live() * 10;
    }
    return result + units::Hero::live();
}
