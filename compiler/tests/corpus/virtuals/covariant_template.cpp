template <class T> struct Rule {
    virtual T& update(T& x, int n) = 0;
};
struct Score {
    int hp = 2;
};
struct Weight {
    int scale = 3;
};
struct Full : Weight, Score {
    int cost = 5;
};
struct Adjust : Rule<Score> {
    Full value;
    Full& update(Score& x, int n) override {
        value.hp = x.hp * value.scale + n;
        return value;
    }
};
int main() {
    Score x;
    Adjust a;
    Rule<Score>& r = a;
    r.update(x, 7).hp += 1;
    return a.value.hp + a.value.cost;
}
