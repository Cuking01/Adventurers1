struct Actor {
    int hp = 2;
    void add(int n) { hp += n; }
    int scaled(int n) const { return hp * n; }
    int& field() { return hp; }
};
int main() {
    Actor player;
    void (Actor::*step)(int) = &Actor::add;
    auto read = &Actor::scaled;
    (player.*step)(5);
    auto ref = &Actor::field;
    ((&player)->*ref)() += 3;
    const Actor& c = player;
    return (c.*read)(4);
}
