#include <algorithm>

struct Card {
    int id;
    Card(int n) : id(n) {}
    Card(const Card&) = delete;
    Card& operator=(const Card&) = delete;
    Card(Card&& other) : id(other.id) { other.id = -1; }
    Card& operator=(Card&& other) {
        id = other.id;
        other.id = -1;
        return *this;
    }
};

bool complete(const Card* cards) {
    bool seen[11]{};
    for (int i = 0; i < 11; ++i) {
        int id = cards[i].id;
        if (id < 0 || id >= 11 || seen[id]) return false;
        seen[id] = true;
    }
    return true;
}

int main() {
    Card cards[] = {Card(4), Card(7), Card(2),  Card(1), Card(0), Card(8),
                    Card(6), Card(9), Card(10), Card(5), Card(3)};
    auto end = cards + 11;
    auto even = [](const Card& card) { return card.id % 2 == 0; };
    auto less = [](const Card& a, const Card& b) { return a.id < b.id; };
    auto split = std::stable_partition(cards, end, even);
    if (split != cards + 6 || split->id != 7 || cards[1].id != 2 || !complete(cards)) return -1;
    split = std::rotate(cards, split, end);
    if (split != cards + 5 || split->id != 4 || !complete(cards)) return -2;
    if (std::partition(cards, end, even) != cards + 6 || !complete(cards)) return -3;
    std::partial_sort(cards, cards + 4, end, less);
    if (cards[0].id != 0 || cards[3].id != 3 || !complete(cards)) return -4;
    std::nth_element(cards, cards + 8, end, less);
    if (cards[8].id != 8 || !complete(cards)) return -5;
    std::sort(cards, end, less);
    end = std::remove_if(cards, end, even);
    if (end != cards + 5 || cards[0].id != 1 || cards[4].id != 9) return -6;
    end = std::unique(cards, end, [](const Card& a, const Card& b) { return a.id / 4 == b.id / 4; });
    if (end != cards + 3) return -7;
    return 100 * cards[0].id + 10 * cards[1].id + cards[2].id;
}
