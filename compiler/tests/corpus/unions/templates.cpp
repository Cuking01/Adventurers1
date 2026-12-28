#include <type_traits>
template <class T> union Payload;
static_assert(std::is_union_v<Payload<int>>);
template <class T> union Payload {
    T data;
    int key;
};
template <class T> union Payload<T*> {
    T* ptr;
    int token;
    T read() const { return *ptr; }
};
template union Payload<long>;
struct Team {
    union Pick {
        Payload<int> picked;
        long score;
    };
};
int main() {
    Team::Pick p{{4}};
    Payload<int*> ref{&p.picked.data};
    auto copy = ref;
    *copy.ptr += 8;
    auto result = ref.read();
    ref.token = 5;
    p.score = 15;
    return result * 100 + ref.token + p.score;
}
