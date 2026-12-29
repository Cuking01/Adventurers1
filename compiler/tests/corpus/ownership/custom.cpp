#include <memory>
#include <utility>
int deleted;
struct Del final {
    int scale;
    void operator()(int* x) { deleted += scale * *x; delete x; }
};
void cleanup(int* x) { deleted += *x; delete x; }
int main() {
    {
        std::unique_ptr<int, Del> x(new int(2), Del{3});
        std::unique_ptr<int, Del> y(new int(5), Del{4});
        x = std::move(y);
        if (deleted != 6 || x.get_deleter().scale != 4) return -1;
        Del d{4};
        std::unique_ptr<int, Del&> z(new int(3), d);
        d.scale = 5;
        std::unique_ptr<int, void(*)(int*)> f(new int(1), &cleanup);
    }
    return deleted;
}
