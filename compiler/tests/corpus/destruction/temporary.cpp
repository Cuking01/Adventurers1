int live = 0;

struct Hold {
    Hold() { ++live; }
    ~Hold() { --live; }
};

int count(const Hold&) { return live; }

int main() {
    int during = 0;
    int after = 0;
    {
        const Hold& outer = Hold();
        during = count(Hold());
        after = count(outer);
    }
    return during * 100 + after * 10 + live;
}
