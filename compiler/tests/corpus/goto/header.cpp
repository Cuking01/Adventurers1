int trace;
struct Choice {
    int id;
    ~Choice() { trace = trace * 10 + id; }
};
int main() {
    int result = 0;
    if (Choice c{6}; c.id > 0) {
        Choice step{3};
        result = step.id;
        goto use;
    } else {
    use:
        result += c.id;
    }
    return result * 100 + trace;
}
