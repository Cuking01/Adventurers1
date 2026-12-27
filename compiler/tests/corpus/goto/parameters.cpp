int trace;
struct Token {
    int id;
    ~Token() { trace = trace * 10 + id; }
};
void visit(Token incoming) {
    goto enter;
enter:
    Token local{incoming.id + 1};
    if (incoming.id < 3) {
        ++incoming.id;
        goto enter;
    }
}
int main() {
    visit(Token{1});
    return trace;
}
