int trace = 0;
struct Key {
    int code;
    ~Key() { trace = trace * 10 + code; }
};
struct Action {
    int cost;
    Key target;
    ~Action() { trace = trace * 10 + cost; }
};
struct Stamp { int tick; };
struct Entry : Stamp, Action { ~Entry() { trace = trace * 10 + tick; } };

int main() {
    {
        const int& n = Action{3, {2}}.target.code;
        if (trace != 0 || n != 2) return -1;
    }
    if (trace != 32) return -2;
    {
        const Action& a = Entry{{7}, {4, {6}}};
        if (trace != 32 || a.target.code != 6) return -3;
    }
    return trace;
}
