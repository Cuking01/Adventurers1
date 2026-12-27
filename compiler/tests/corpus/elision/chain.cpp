int created = 0;
int live = 0;

struct Permit {
    int id;
    Permit(int value) : id(value) {
        ++created;
        ++live;
    }
    Permit(const Permit&) = delete;
    Permit(Permit&&) = delete;
    ~Permit() { --live; }
};

Permit issue(int id) { return Permit(id); }
Permit reserve(int index) { return issue(index + 1); }
int read(Permit permit) { return live * 10 + permit.id; }

int main() {
    int result = read(reserve(5));
    return created * 1000 + live * 100 + result;
}
