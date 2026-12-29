#include <type_traits>
namespace Input {
typedef enum { Hold = 4, Fire = Hold + 1 } Command, *CommandPtr;
typedef enum State : unsigned { Idle = 7, Ready = 8 } StateName;
}
struct Unit {
    typedef enum { Mist = 3, Snow = 4 } Kind;
    Kind kind;
};
int main() {
    Input::Command c = Input::Fire;
    Input::CommandPtr p = &c;
    static_assert(std::is_same_v<Input::StateName, Input::State>);
    typedef enum { Local = 21 } LocalKind;
    LocalKind local = Local;
    Unit u{Unit::Snow};
    return int(*p) + int(Input::Ready) + int(u.kind) + int(local) + 4;
}
