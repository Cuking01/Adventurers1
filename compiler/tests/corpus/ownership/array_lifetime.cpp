#include <memory>
int made = 0, destroyed = 0;
struct Job {
    int id;
    Job() : id(++made) {}
    ~Job() { destroyed = destroyed * 10 + id; }
};
int main() {
    using Block = Job[3];
    auto p = static_cast<Block*>(::operator new(sizeof(Block)));
    std::construct_at(p);
    if (made != 3 || (*p)[1].id != 2) return -1;
    std::destroy_at(p);
    ::operator delete(p);
    return destroyed;
}
