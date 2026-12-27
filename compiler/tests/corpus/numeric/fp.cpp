double score(double damage, double hp) {
    if (hp <= 0.0) return 0.0;
    return (hp - damage * 0.625) / 8.0;
}

int main() {
    double out = score(12.0, 100.0);
    out += score(-3.25, 2.0);
    return static_cast<int>(-out * 1024.0) + (score(3.0, 0.0) == 0.0);
}
