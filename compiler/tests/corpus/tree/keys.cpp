#include <map>
#include <string>
int main() {
    std::map<std::string, int> votes;
    votes["red"] = 12;
    std::string blue("blue");
    votes[blue] = 7;
    votes["red"] += 4;
    if (votes.begin()->first != blue || votes.at("red") != 16) return -1;
    auto copy = votes;
    votes.clear();
    return copy.at("red") + copy.at(blue);
}
