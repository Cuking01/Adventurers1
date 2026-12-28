#include <vector>
#include <utility>

// A bounded trace keeps the unoptimized version inside the same VM budget.
int main() {
    std::vector<int> a, b;
    unsigned seed = 1951;
    int result = 0;
    for (int i = 0; i < 64; ++i) {
        seed = (seed * 251 + 101) % 65521;
        int x = int(seed % 17);
        if (a.empty()) a.push_back(x);
        unsigned j = seed % a.size();
        switch (seed % 11) {
        case 0: a.emplace(a.begin() + j, a.back()); break;
        case 1: a.resize(seed % 8); break;
        case 2: a.erase(a.begin() + j); break;
        case 3: a.push_back(a[j]); break;
        case 4: a.swap(b); break;
        case 5: a.resize(seed % 11, a[j]); break;
        case 6: a.insert(a.begin() + j, 2, a[j]); break;
        case 7: b = a; break;
        case 8: a.assign(seed % 9, a[j]); break;
        case 9: a.shrink_to_fit(); break;
        default: a.emplace_back(x);
        }
        for (int v : a) result = (result * 23 + v) % 1000003;
    }
    return result;
}
