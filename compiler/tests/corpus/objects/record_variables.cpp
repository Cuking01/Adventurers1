namespace Match {
struct Point { int x, y; } origin = {2, 3}, *active = &origin;
struct Row { int key; int value; } entries[2] = {{4, 5}, {6, 7}};
struct Roster {
    struct Member { int score; } leader, partner;
} roster{{7}, {8}};
}

int main() {
    int total = Match::active->x + Match::origin.y;
    for (const auto& [key, value] : Match::entries) total += key + value;
    auto& [leader, partner] = Match::roster;
    return total + leader.score + partner.score;
}
