#include <iterator>
#include <set>
#include <utility>
int main() {
    std::set<std::pair<int,int>> values{{2, 17}, {4, 42}};
    return values.rbegin()->second;
}
