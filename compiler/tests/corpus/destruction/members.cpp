int trace = 0;

struct Tag {
    int id;
    ~Tag() { trace = 10 * trace + id; }
};

struct Group {
    Tag a{1};
    Tag b[2]{{2}, {3}};
    ~Group() { trace = 10 * trace + 4; }
};

int main() {
    {
        Group group;
    }
    return trace;
}
