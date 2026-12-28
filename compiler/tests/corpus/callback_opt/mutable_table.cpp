using U = unsigned long long;
struct Offer {
    U action, score;
};
U pool[] = {5, 7, 9};
U* focus = &pool[0];

Offer charge(U slot) {
    *focus += pool[slot];
    return {1, *focus};
}
Offer redirect(U slot) {
    U* previous = focus;
    focus = &pool[slot];
    *previous += 1 + slot;
    return {2, *focus + *previous};
}
using Policy = Offer (*)(U);
Policy plans[] = {charge, redirect, charge};

U strategy() {
    static U turn;
    U mask = ++turn & 7;
    U result = 0;
    for (U i = 0; i < 3; ++i) {
        if (!(mask & (1ULL << i))) continue;
        Offer offer = plans[i](i);
        plans[(i + 1) % 3] = offer.action == 1 ? redirect : charge;
        result = result * 37 + offer.score;
    }
    return result ^ *focus;
}

int main() {
    U total = 0;
    for (int i = 0; i < 128; ++i)
        total = total * 17 + strategy();
    return static_cast<int>(total & 65535);
}
