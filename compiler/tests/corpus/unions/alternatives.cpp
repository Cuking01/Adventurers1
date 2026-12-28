struct Position {
    int x, y;
};
union Payload {
    int id;
    Position position;
    int area[3];
};
enum class Tag { tile, direct, spread };
struct Action {
    Tag tag;
    Payload payload;
    int value() const {
        switch (tag) {
        case Tag::direct:
            return payload.id;
        case Tag::tile:
            return payload.position.x * 10 + payload.position.y;
        case Tag::spread:
            return payload.area[0] + payload.area[1] + payload.area[2];
        }
        return -1;
    }
};
Action propose(int n) {
    Action action{Tag::direct, {n}};
    if (n % 3 == 0) {
        action.tag = Tag::tile;
        action.payload.position.x = n;
        action.payload.position.y = 2;
    }
    if (n % 3 == 1) {
        action.tag = Tag::spread;
        for (int i = 0; i < 3; ++i)
            action.payload.area[i] = n + i;
    }
    return action;
}
int main() {
    Action buffer[] = {propose(1), propose(2), propose(3)};
    Action backup = buffer[2];
    for (int i = 0; i < 21; ++i)
        buffer[i % 3] = propose(i);
    return backup.value() + buffer[0].value() + buffer[1].value() + buffer[2].value();
}
