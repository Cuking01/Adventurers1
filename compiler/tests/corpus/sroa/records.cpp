using U = unsigned long long;
struct Rule {
    U hp, cost, utility;
};

U lookup(U x, U y) {
    U values[2] = {x + 7, y * 5};
    return values[x & 1];
}

U better(U x, U y) {
    U values[2] = {x + 7, y * 5};
    return values[x < y];
}

U policy(U x, U y) {
    Rule rules[2] = {{x, y ^ 13ULL, x - y}, {x & 3, y + x, y - x}};
    U outcome = x * y;
    for (U i = 0; i < 8; ++i) {
        const Rule& rule = rules[(x >> i) % 2];
        outcome += rule.utility * 7ULL + (rule.hp ^ rule.cost);
        if (outcome > y)
            ++rules[0].hp;
        else
            rules[1].cost ^= i;
    }
    return outcome;
}

int main() {
    U result = 0;
    for (U i = 0; i < 12; ++i)
        result ^= policy(lookup(i, i + 1), better(i, 10 - i));
    return int(result & 65535ULL);
}
