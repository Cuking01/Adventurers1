struct Hit {
    int damage = 6;
    virtual int score() const { return damage; }
};

struct Crit : Hit {
    int factor = 3;
    int score() const override { return Hit::score() * factor; }
};

int evaluate(const Hit& hit) { return hit.score(); }

int main() {
    Crit crit;
    Hit plain = crit;
    int initial = evaluate(plain);
    plain.damage = 4;
    Hit& subobject = crit;
    subobject = plain;
    return initial * 1000 + evaluate(crit) * 10 + evaluate(plain);
}
