int trace;
struct Turn {
    int id;
    explicit operator bool() const { return id < 4; }
    ~Turn() { trace = trace * 10 + id; }
};
int main() {
    int i = 0;
    for (Turn match{8}; Turn turn{++i};) {
        Turn current{turn.id + 4};
        if (turn.id == 1) continue;
        goto end;
    }
end:
    return trace;
}
