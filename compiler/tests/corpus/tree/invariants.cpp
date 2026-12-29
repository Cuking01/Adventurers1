#include <set>
#ifndef TREE_STEPS
#define TREE_STEPS 12
#define TREE_KEYS 7
#endif

#ifdef __ADVCC__
using Link = std::__adv_rb_link;
using Node = std::__adv_rb_node<int>;
static_assert(sizeof(Link) == 1 && sizeof(Node) == 2);

// Cross-check the packed links independently of find and iterator traversal.
// A positive result gives the common black height including the null leaf.
int check(Link* node, Link* parent, int low, int high) {
    if (!node) return 1;
    if (parent != node->parent()) return -1;
    int n = static_cast<Node*>(node)->value;
    if (n <= low || n >= high) return -2;
    if (node->red() && parent->red()) return -3;
    int left = check(node->left(), node, low, n);
    if (left < 0) return left;
    int right = check(node->right(), node, n, high);
    if (right < 0) return right;
    if (left != right) return -4;
    return left + !node->red();
}
#endif

int main() {
    std::set<int> s;
    unsigned seed = 10;
    bool present[TREE_KEYS]{};
    for (int step = 0; step < TREE_STEPS; ++step) {
        seed = (seed * 37 + 9889) % 19997;
        int key = seed % TREE_KEYS;
        if (seed & 1u) {
            auto result = s.insert(key);
            if (result.second == present[key] || *result.first != key) return 10;
            present[key] = true;
        } else {
            if (s.erase(key) != static_cast<unsigned>(present[key])) return 11;
            present[key] = false;
        }
#ifdef __ADVCC__
        Link* header = s.end().current;
        if (header->parent() && header->parent()->red()) return 12;
        int report = check(header->parent(), header, -1, TREE_KEYS);
        if (report < 0) return 20 - report;
#endif
        auto it = s.begin();
        int count = 0;
        for (int i = 0; i < TREE_KEYS; ++i) {
            if (!present[i]) continue;
            if (it == s.end() || *it != i) return 13;
            ++it;
            ++count;
        }
        if (it != s.end() || count != int(s.size())) return 14;
        for (int i = TREE_KEYS - 1; i >= 0; --i) {
            if (!present[i]) continue;
            if (it == s.begin()) return 15;
            --it;
            if (*it != i) return 16;
        }
        if (it != s.begin()) return 17;
    }
    while (!s.empty()) s.erase(s.begin());
    return 0;
}
