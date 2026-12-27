int main() {
    int hp = 7;
    int n = 0;
    goto assign;
    int value;
    int* next;
assign:
    next = &hp;
    value = *next + 1;
    hp = value;
    if (++n < 4) goto assign;
    return hp;
}
