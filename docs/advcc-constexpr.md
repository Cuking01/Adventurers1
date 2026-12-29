# advcc 编译期求值

可以用同一个 constexpr 函数在编译时检查配置，在运行时计算动态结果。下面的技能表按技能和加点档位索引。两处 static_assert 在编译时验证总消耗，main 中的参数也可以换成运行时读到的变量。

~~~cpp
struct Cost {
    int base;
    int bonus[3];
    constexpr int at(int rank) const { return base + bonus[rank]; }
};

constexpr Cost costs[] = {{10, {0, 3, 7}}, {15, {0, 1, 4}}};

constexpr int total(int rank) {
    int values[2] = {};
    for (int i = 0; i < 2; ++i) values[i] = costs[i].at(rank);
    return values[0] + values[1];
}

static_assert(total(0) == 25);
static_assert(total(2) == 36);
int main() { return total(1); }
~~~

## 可用范围

- 标量运算沿用 VM 的整数、浮点数和转换规则。支持分支、短路、循环、switch、break、continue、递归、重载、默认参数，以及函数模板的推导和显式实参。
- 局部内建数组可读写，可用引用传给函数。下标只求值一次。范围 for 可按值读取标量和记录，也可用引用访问元素。
- 多维内建数组允许省略内层花括号及最外层长度。`int a[][2] = {1, 2, 3}` 得到两行，最后一格为 0。行首的显式花括号单独初始化一行，超长会报错。字符数组的字符串初值占一行，长度应包含结尾的零。局部、全局和常量求值共享分组规则，记录型元素内部仍建议写出花括号。
- constexpr 数组和类对象可以作全局查表数据。全局对象在编译时生成单元序列，按运行期的实际使用需求写入程序初始映像。字符串末尾有一个零单元。sizeof 按 VM 单元计数，类型查询本身不会执行操作数。字符约定见 docs/advcc-literals.md。
- 支持简单聚合、显式类型的构造表达式、constexpr 构造函数、成员默认值和返回标量、记录或 void 的 constexpr 成员函数。成员按声明顺序初始化。构造函数可以先委托给同类的另一个构造函数，再执行自身的函数体。委托循环会触发诊断。类模板实例和成员模板也可以使用这些能力。
- 默认实参按声明位置查找名字，每次省略实参时重新求值。花括号按参数类型初始化，可以生成记录、常量引用绑定的临时对象或数组、初始化列表。函数指针和成员函数指针参数可以从重载组选择默认回调。复制列表初始化会拒绝显式构造函数和窄化转换。
- 箭头访问逐层调用成员 operator->，支持返回指针、引用代理和按值返回的代理。每层仅求值一次，中间临时对象保留到完整表达式结束，未求值语境只检查类型。与运行时代码生成一致，同一条链重复出现相同类型的代理会报递归错误。
- 普通局部变量只在这次求值中生效。编译器会拒绝未初始化的读取、越界访问、修改常量或外部对象、读取可变全局数据，以及在常量求值时调用普通函数。未执行的短路分支不会读取数据或产生副作用。
- 函数可按值接收和返回记录，也能以引用参数读取或修改本次求值创建的对象。支持同类型局部拷贝、记录赋值语句、嵌套调用、递归、条件选择、直接读取返回值的字段，以及在成员函数中复制 `*this`。
- `constexpr auto` 可以从记录、函数调用和标量推导类型。类内的 `static constexpr auto` 同样支持。普通函数内的 `auto` 按值创建独立对象，`auto&` 引用现有对象。
- 通过 `object.limit`、`pointer->limit` 和 `Type::limit` 访问同一个静态数据成员时，类型和存储位置一致。前两种写法会先求值左侧表达式一次。例如 `next().limit` 会调用 next，即使结果只依赖静态常量。sizeof 的操作数和未执行的短路分支不产生这些副作用。读取可变静态成员的值仍不能构成常量表达式。
- `auto p = object.score` 和 `auto p = &pointer->score` 也会求值左侧一次。静态函数指针不保存对象，临时接收对象销毁后仍可调用。访问权限在形成指针时检查。遇到重载时，给指针的初始化、赋值或返回值提供精确的函数签名。为了兼容不同的宿主编译器，重载组建议写成 `int (*p)(int) = Type::score`。如需把重载组传入函数，先用该方式选出一个指针。
- 常量记录或表格按只读数据保存。值参数可以拿到可修改的副本，引用参数仍遵守原对象的 const 限定。

## 可变状态的常量初始化

`constinit` 要求初始值在编译期可求出。变量是否可写仍由类型上的 const 决定。支持全局变量、静态数据成员和函数内 static，涵盖标量、数组、简单聚合、constexpr 构造的记录、指针表和直接绑定静态对象的左值引用。声明使用 constinit 后，同一翻译单元中的定义也要写 constinit。

~~~cpp
struct Meter {
    int left;
    constexpr explicit Meter(int n) : left(n) {}
};
constinit Meter available{3};
constinit int& budget = available.left;
int decide() {
    static constinit int attempts = 0;
    ++attempts;
    return budget > 0 ? --budget : -1;
}
~~~

这些单元进入每个实例的初始映像，在动态全局初始化和用户 init 之前可用。函数内 static constinit 不需要首次进入时的初始化标志。数据指针和回调在链接时分别重定位。导入模块要通过共同声明与实现约定常量初始化，链接器只检查类型和存储布局。

无初始化式的静态标量和标量数组初始化为零。类对象需要完整的常量结果，可用 `{}` 显式初始化聚合。引用只支持同类型的静态左值，不能保存临时对象或自动局部变量的地址。静态构造进入与 constexpr 相同的步数和深度限制。

## 结构化绑定与范围循环

常量求值和运行期都支持用结构化绑定访问内建数组、普通记录、std::array、std::pair 和 std::tuple。下面的例子按引用修改每一项，再按值读取结果。

~~~cpp
#include <array>
#include <utility>

constexpr int score(int step) {
    std::array<std::pair<int, int>, 3> turns{{{1, 2}, {3, 4}, {5, 6}}};
    for (auto& [cost, count] : turns) count += step * cost;
    int total = 0;
    for (auto [cost, count] : turns) total += cost * count;
    return total;
}

static_assert(score(2) == 114);
int main() { return score(1); }
~~~

声明只求值一次初始化表达式。`auto [x, y]` 从已有对象创建副本，`auto& [x, y]` 直接绑定原对象。即使使用 `auto&&` 绑定临时对象，两个名字本身仍是左值。按值分解内建数组时保留元素的 const，按值分解普通记录时移除最外层 const。记录若含纯数据公有基类，所有参与绑定的字段必须在同一个可访问的子对象中。

std::pair 和 std::tuple 可以有左值引用元素。比如 `auto [hp, mp] = std::tie(health, mana)` 中的 hp 仍然引用 health。引用经过复制和 std::get 转发后仍遵守原存储的生命周期。不能把含引用元素的对象写入全局常量。解构 std::tuple 时会沿脚本头的 head 和 tail 逐层取值，复制前仍须由重载选择确认具体构造函数可按成员复制。

自定义类型也可通过 std::tuple_size、std::tuple_element 和 constexpr get 选择绑定元素，见 docs/advcc-tuple.md。普通记录支持左值引用和右值引用字段。复制左值引用保留所指对象。含右值引用的记录可按成员移动，隐式复制会被拒绝。含引用字段的隐式赋值也会被拒绝。与元组引用一样，含引用字段的值不能写入独立的全局常量映像。

用花括号初始化聚合引用字段时，直接绑定的临时对象随聚合对象释放。该关系可以嵌套，字段指向普通子对象时以完整临时对象为准。引用经过函数转交、圆括号聚合初始化以及从函数返回含临时引用的聚合对象都不会延长临时对象的寿命。求值器在读取失效地址时报错。例子见 compiler/tests/corpus/constant_bindings/reference_temporaries.cpp。

对 25 个 C++20 小程序比较了 GCC 13、Clang 18 和 Clang 21。三者在 19 个程序上意见相同。两个 auto 接收聚合纯右值的程序沿用直接构造，与 GCC 一致。四个经圆括号、返回引用、引用成员及脱离作用域的指针间接访问临时对象的程序，按 Clang 诊断悬空访问。

范围循环支持内建数组、元素同类型的非空花括号列表、std::array 和可迭代的记录。若类内同时找到 begin 与 end，则按成员调用，包含继承的成员、可调用字段和函数指针字段。若只找到一个或两个都没有，则仅按实参相关查找一对自由函数。不会把全局作用域中另一个不相关的函数混入候选。

范围表达式、begin 和 end 各求值一次。起点和终点分别初始化为局部对象，可以是不同类型。即使 begin 返回引用也按值复制迭代器。内建数组与一对指针直接执行指针运算。记录迭代器可重载 !=、前置 ++ 与解引用，常量求值时这些操作需要满足普通 constexpr 调用的条件。每次迭代的绑定和按值副本在该轮结束时失效。continue 仍执行自增，break 与提前返回不会多走一步。见 compiler/tests/corpus/constant_bindings/range_*.cpp 和 compiler/tests/corpus/range/iterator_lifetime.cpp。

运行时和常量求值都采用 C++23 的范围初始化规则。比如 `for (int n : view(makeTable()))` 中，若 view 以引用接收临时表并返回它的引用，临时表在整个循环内仍然有效。这也覆盖逗号表达式中的临时对象和条件表达式实际执行的分支。离开循环时按构造逆序清理，提前返回和 break 同样执行清理。按值传进 view 的形参仍在函数中结束寿命，不能从函数返回指向它的引用。循环后也不能再使用指向临时表元素的指针。

compiler/tests/corpus/cpp23/range_*.cpp 在支持 `__cpp_range_based_for >= 202211L` 的工具链走新语法。Clang 21 直接核对析构顺序和求值结果。旧版宿主通过显式声明中间对象表达同一寿命。

## 转换运算符

记录可以提供 constexpr 或 consteval 转换运算符。下面的对象在条件中检查是否仍有余额，在需要数量时返回原值。

~~~cpp
struct Budget {
    int left;
    constexpr explicit operator bool() const { return left > 0; }
    constexpr explicit operator int() const { return left; }
};

constexpr Budget pool{3};
static_assert(pool);
static_assert(!Budget{0});
constexpr int amount = static_cast<int>(pool);
int main() { return pool ? amount : 0; }
~~~

标量初始化、赋值、传参和返回值按目标类型选取转换函数。显式转换和直接初始化允许匹配目标的 explicit 运算符。static_assert、if constexpr、普通分支、循环条件、条件运算符以及 `!`、`&&`、`||` 支持 explicit operator bool。写成 `constexpr bool ready = pool;` 时发生隐式转换，上例会报告没有匹配的转换函数。

内建算术需要唯一的隐式转换。遇到同时提供 int 和 double 的类型，可以先用 static_cast 选择一个。未执行的短路分支与 sizeof 的操作数不会调用转换函数。

转换可以返回标量左值引用。绑定局部变量后，对该引用的修改会写回对应字段。求值器会拒绝指向转换函数局部变量的返回引用，也会拒绝用临时接收对象的字段引用初始化一个存活更久的局部引用。可以把这种临时引用直接传给同一表达式中的函数。

无须显式写出记录类型即可使用合适的 constexpr 转换构造函数。例如可以直接把 `"target"` 传给接收 std::string_view 的函数，也可以声明 `constexpr std::string_view name = "target";`。参数、返回值、数组元素及成员初始化均会检查可访问性、explicit 和所选的构造函数体。一次隐式转换最多经过一次用户定义转换。

转换函数可以来自基类。求值器会定位转换函数所属的子对象，因此既能处理 `std::is_same<int, int>{}` 这样的空标记，也能读取多重继承中第二个基类的字段。

constexpr 转换函数还可以返回类对象或类引用。直接返回的对象可以构造到结果位置，引用结果保留所指的原对象及其生命周期。条件表达式会检查两个方向的可转换性，只求值被选择的分支。构造与转换的选择规则见 docs/advcc-initialization.md。常量求值仍不支持虚派发。

## 非虚继承与重载组

常量求值按声明顺序构造各个直接基类，再初始化派生类自己的字段。可以在聚合初始化中为每个基类单独写一组花括号，也可以在 constexpr 构造函数的初始化列表中调用基类构造函数。对同名字段可用 `actor.Mana::value` 指定访问路径。

通过 `using` 可以把不同基类的同名成员组成重载组。下面的两个 Lambda 分别处理整数和浮点数。返回的对象保存了第二个 Lambda 捕获的加成。

~~~cpp
template<class... F> struct Overload : F... { using F::operator()...; };
template<class... F> Overload(F...) -> Overload<F...>;

constexpr auto build(int bonus) {
    return Overload{
        [](int hp) { return hp + 1; },
        [bonus](double mp) { return int(mp * 2) + bonus; }
    };
}

constexpr auto rank = build(8);
static_assert(rank(4) == 5 && rank(3.5) == 15);
int main() { return rank(4) * 100 + rank(3.5); }
~~~

求值器与运行期共用重载选择逻辑。选择成员后，函数体在对应的基类子对象上执行。显式导入的成员按 using 所在位置的访问级别检查。多个基类提供同名方法且没有显式导入时，直接调用会报告歧义。

派生对象可以绑定到可访问且路径唯一的基类引用，引用的有效期受完整对象约束。普通聚合也可以按值复制基类部分。目标基类有用户声明的构造函数，或在切片赋值时存在自定义赋值重载，求值器会保守拒绝直接复制。派生类指针可以转换到路径唯一且可访问的基类指针，空指针仍为空。指针比较和条件运算符会先确定共同类型。指向基类子对象的指针仅覆盖该子对象，即使原对象属于数组也不能用基类指针遍历整个数组。

在常量表达式中，`static_cast` 可以把指针或引用转回非虚派生类。求值器会沿完整对象中的实际继承路径验证类型和位置。同样大小的独立基类对象、按值切片后的副本，以及菱形中另一侧的同名基类都不能通过。转回完整对象后可继续使用原数组的范围。逆向转换的成员函数指针也会检查接收对象。运行时沿用低开销的地址调整，调用方需保证对象匹配。

## 运算符和返回引用

constexpr 成员函数可以重载下标和函数调用运算符，也可用成员或自由函数定义常用算术、比较、逻辑、复合赋值和自增自减运算。内建 `&&`、`||` 保持短路。重载逻辑运算符时，两边都要传给函数。

下面的例子在输入表的副本上调整分数，通过下标更新记录，然后挑出得分高的选项。

~~~cpp
#include <algorithm>
#include <array>

struct Move {
    int score;
    int index;
    constexpr bool operator<(const Move& other) const {
        return score < other.score;
    }
};

using Moves = std::array<Move, 2>;
constexpr Moves initial{{{5, 0}, {8, 1}}};

constexpr int choose(Moves moves, int extra) {
    moves[0].score += extra;
    return std::max(moves.front(), moves.back()).index;
}

static_assert(choose(initial, 2) == 1);
static_assert(choose(initial, 4) == 0);
int main() { return choose(initial, 1); }
~~~

支持返回标量、记录和内建数组的左值引用，包括 `auto&` 和 `const auto&`。返回值必须引用只读常量表、调用该成员的对象、从调用方借用的存储，或这些对象的子对象。引用始终指向原存储。通过 `std::array` 的下标、front 或 back 得到可写引用时，修改会写回原元素。用户记录中的引用字段仍不支持。

函数的局部变量和按值形参不能通过返回引用离开函数，即使该形参直接使用调用前创建的临时对象存储。像 `std::min(3, 5)` 这样从临时实参获得的引用，可以在当前表达式中立即读取或传给另一个函数。把这个结果绑定到存活更久的局部引用会报错。

## 指针与算法

一次求值中可以对局部对象和只读常量取地址，也可用指针遍历内建数组、字符串字面量及 std::array。下面先修改数组副本，再用迭代器找出最优选项的下标。

~~~cpp
#include <algorithm>
#include <array>

constexpr std::array<int, 4> scores{2, 4, 6, 8};

constexpr int best(int bonus) {
    auto values = scores;
    int* next = values.data() + 1;
    next[1] += bonus;
    auto winner = std::max_element(values.begin(), values.end());
    return winner - values.data();
}

static_assert(best(1) == 3);
static_assert(best(4) == 2);
int main() { return best(4); }
~~~

指针记录所属对象和所在位置。数组元素的地址保留原数组的范围，记录里一个字段的地址只能访问这个字段。允许形成数组尾后指针，解引用时必须回到有效区间。指针相减或比较先后次序时必须属于同一范围。差值以元素为单位。求值器检查空指针解引用、越界偏移、只读写入，以及局部变量离开作用域或临时对象过期后继续解引用的情况。

函数可以通过指针修改调用方的存储，也可返回指向调用方对象或只读表的指针。指针编号只在本次求值内有效。同一次求值里可以在记录和闭包中保存指针。例如，可以取 std::span 的子区间进行排序，也可以用 std::string_view 查找分隔符。也可以使用多级指针和指针数组，例如将角色指针放入 std::array，按血量排序后修改原对象。中间指针变量和最终对象的生命期分别检查。需要在有限的求值范围之外保存地址时，可以使用下面的常量指针。常量求值期间仍不能把地址转换为整数。

### 长期保存的常量指针

可以保存指向命名的全局 constexpr 对象、类的静态 constexpr 数据成员和字符串字面量的指针。支持指针数组、含指针的聚合、闭包按值保存的指针、std::string_view 和非虚基类子对象。编译期多次读取同一个对象保留其身份和可访问范围，运行时用到它时再分配 VM 全局单元。

~~~cpp
#include <string_view>
constexpr int weights[] = {4, 9, 2};
constexpr const int* best = weights + 1;
constexpr std::string_view action = "skill/freeze";
constexpr auto skill = action.substr(6);
static_assert(best[1] == 2 && skill.size() == 6);
int main() { return *best + int(skill.size()); }
~~~

保存指针时，记录底层对象、单元偏移、数组长度和当前位置。下次求值重新建立受范围约束的指针。若是派生对象的基类视图，还保留转换前的位置。由此可在常量表达式中验证解引用、指针相减和向下转换。链接使用的重定位项见 docs/advcc-link.md。

自动局部对象与临时对象的地址不能写进常量表。这个规则也适用于具有自动存储期的局部 constexpr 变量。暂不支持常量表内的自引用和循环引用。

在运行时函数内求常量表达式时，已知类型的局部对象可直接绑定引用形参。例如 `std::size(items)` 可以从数组类型取得长度，固定容量容器的 `size()` 也可以返回模板参数。若求值需要读取该局部对象的运行时数据、修改它或保留其地址，编译器会拒绝。此规则还没有扩展到引用本身的值未知的引用形参。回归见 compiler/tests/corpus/constants/local_array.cpp 和 compiler/tests/corpus/constants/local_parameter.cpp。

可变全局对象的地址也可以写入常量表，包括通过 extern 导入的数组。求值器允许取地址、选取子对象、计算同一数组中的距离和检查边界。读取可变对象或修改全局存储必须等到运行期。即使 const int 由动态初始化得到，取地址时也不会执行初始化函数。

运行样例在 compiler/tests/corpus/constant_addresses。

已对照 C++20 测试 std::array 的 data、begin、end 和 fill，以及 find、count、copy、transform、max_element、iota、accumulate 和 inner_product 等算法。排序和二分查找可以直接使用脚本库默认比较器，也可以传入函数对象或 Lambda。

## Lambda 与算法

普通 Lambda 和泛型 Lambda 都能用于常量求值。调用运算符可以省略 constexpr，实际执行的路径仍须满足上面的限制。下面的例子先按速度降序排列，再统计达到门槛的角色数。

~~~cpp
#include <algorithm>
#include <array>

constexpr int ready(int minimum) {
    std::array<int, 5> speed{7, 3, 1, 6, 9};
    std::sort(speed.begin(), speed.end(), [](int a, int b) { return a > b; });
    return std::count_if(speed.begin(), speed.end(),
                         [minimum](auto value) { return value >= minimum; });
}

static_assert(ready(6) == 3);
int main() { return ready(7); }
~~~

支持显式捕获、默认值捕获和默认引用捕获，包括嵌套闭包及初始化捕获。按值捕获保留创建时的内容，带 mutable 的闭包可独立修改自己的副本。引用捕获保留原对象的身份，副本也会引用同一对象。advcc 按捕获列表的书写顺序完成初始化。为了让原生 C++ 编译器也得到一致结果，建议先把有先后依赖的表达式分开求值。

可以按值返回闭包，保存在全局 constexpr 变量中，也可以在同一次求值里返回引用调用方存储的闭包。引用捕获的目标有静态存储期时，闭包也可以写入常量表。若引用指向局部变量，即使包在另一层闭包里也不能逃逸。求值器会拒绝通过引用读取已离开作用域的变量。无捕获 Lambda 可转换为兼容签名的函数指针并在常量求值中间接调用。

全局变量保存的无捕获 Lambda 也能参与常量求值。调用或转换成函数指针只需要闭包类型，变量本身可以用普通 auto 声明。全局函数对象也可调用不读取对象状态的 constexpr 成员。读取非常量全局变量、其成员或捕获的值仍会报错。

在成员函数中，`[this]` 捕获当前对象的指针，`[*this]` 捕获对象的副本。默认捕获也可以隐式引用当前对象。嵌套 Lambda 的 this 仍指向它的外层代码所访问的对象。下例中 preview 修改自己的副本，apply 修改原对象。

~~~cpp
struct Mana {
    int left;
    constexpr int run() {
        auto preview = [*this](int n) mutable { return left -= n; };
        auto apply = [this](int n) { return left -= n; };
        int next = preview(3);
        return 10 * next + apply(1);
    }
};

static_assert(Mana{9}.run() == 68);
int main() { return Mana{8}.run(); }
~~~

捕获局部指针时，`[p]` 保存当前指针值，`[&p]` 访问原来的指针变量。两者都不会延长所指对象的生命。允许按值保存指向全局常量的指针或空指针。闭包若引用已销毁对象，其嵌套副本同样不能写入全局常量。通过 std::ref 或 std::cref 引用局部数据时也受相同限制。

类可以在构造函数中记录 this 或成员地址。用纯右值直接初始化时，构造期间取得的地址属于目标对象，包括嵌套成员。普通复制和移动保留指针原值。按值返回具名局部变量时，若其中的指针指向该局部变量，调用方不能继续解引用。

泛型 Lambda 可以推导实参类型，也可以显式调用 `f.operator()<int>(x)`。模板实参、局部类型和尾置返回类型中的 decltype 查询使用当前作用域的类型，不会执行被查询的表达式。只在 sizeof 或 decltype 中出现的外部变量可以保留类型信息，无须复制其值。

## 参数、复制与移动

advcc 从左到右计算实参。假设 `box.n` 起初是 3，`bump(box)` 会将它增加到 4。在 `score(box, bump(box))` 中，第一个形参若为 `Box`，看到的是 3。若为 `const Box&`，进入函数时看到的是 4。为兼容原生 C++ 编译器，建议先完成修改，再单独调用评分函数。

求值器在重载选择前保留实参的地址。确定形参类型后，按值传递会在求值下一个实参前构造当前副本，按引用传递保留原地址。这样，构造模板对源对象的修改在后续实参中已经可见。脚本按书写顺序求值实参，标准 C++ 程序不应依赖这一顺序。同类型的完整临时对象可以直接作为结果或参数，因此 `return Token{n}` 和 `read(makeToken())` 可以用于禁止复制和移动的 Token。

支持 `static_cast<T&&>`、`std::move`、`std::forward<T>`、引用折叠，以及简单转发函数的 `auto&&` 和 `decltype(auto)` 返回值。具名右值引用作为表达式仍是左值。下面的两次调用选择不同的重载。

~~~cpp
#include <utility>

struct Order { int count; };
constexpr int send(Order& order) { return order.count; }
constexpr int send(Order&& order) { return order.count + 10; }

template<class T>
constexpr int dispatch(T&& order) {
    return send(std::forward<T>(order));
}

constexpr int run() {
    Order draft{2};
    Order&& alias = std::move(draft);
    ++alias.count;
    return dispatch(alias) + dispatch(std::move(alias));
}
static_assert(run() == 16);
int main() { return run(); }
~~~

std::move 本身只改变值类别。例中的 alias 仍引用 draft，修改会写回原对象。临时值直接绑定到局部右值引用时可以延长生命周期。通过函数返回的引用不会延长临时实参的生命周期，例如把 `std::move(Order{2})` 的结果保存为局部引用会被拒绝。

必须实际传递记录时，求值器逐层检查成员类型、特殊成员函数和访问权限。支持隐式逐成员复制或移动，也支持常规 `= default` 操作。允许删除复制并保留默认移动，按值返回具名局部记录时可隐式移动。只有复制函数时，右值也可使用匹配的 const 引用复制。

同类型的构造模板与普通复制、移动构造函数一起参加重载选择。可变左值传给 `template<class T> Box(T&)` 时，它能优于隐式的 `Box(const Box&)`，求值器会执行选中的 constexpr 模板。转换同样好时，优先采用普通复制或移动。直接初始化和简单按值捕获还会考虑 explicit 构造函数，用等号初始化或普通按值传参则排除它们。只有选中的操作才需要满足访问、删除和常量求值限制。

同类型赋值也会同时比较隐式赋值、显式声明的赋值操作和赋值模板。支持执行选中的普通 constexpr 复制、移动赋值函数和模板函数。若右侧按值传递，求值器会先构造形参，再计算左侧对象。隐式或默认赋值表达式返回左侧对象的引用，自定义赋值函数则按其声明返回。示例见 compiler/tests/corpus/constant_assignments。

普通的 constexpr 复制、移动构造会依次执行成员初始化和函数体，也可以委托给其他构造函数。隐式和显式默认的操作按声明顺序处理基类、字段和数组元素，逐项选择构造或赋值函数。复制引用字段保留原绑定。复制构造期间在目标字段中保存自身地址、通过引用修改源对象等操作会保留其实际结果。若副本保存了源对象的地址，源对象结束生命周期后不能解引用该地址。

当基类或字段的操作不可用，导致外层隐式或显式默认的移动构造、移动赋值被删除时，外层的这个移动操作退出重载集合。此时右值仍可选择复制或转发模板。程序员直接写出的 `= delete` 移动操作仍参与重载，选中后报错。若子对象没有声明移动操作，但其复制可以接收右值，外层的移动操作仍可逐项处理其他可移动字段。

完整纯右值仍按消除复制的规则处理。union 的存储限制保证其候选字段可以按表示复制，复制时同时保留当前活动成员。为避免跳过实际执行，遇到已删除、无法访问或需要执行非 constexpr 函数体的成员操作会给出诊断。示例见 compiler/tests/corpus/constant_special_members。

构造模板或赋值模板因实参推导、替换失败而全部退出候选时，仍按正常规则检查复制、移动或赋值操作。这允许视图通过 `enable_if_t` 排除同类型的范围构造，同时保留被删除的复制构造函数的诊断。示例见 compiler/tests/corpus/constant_copies。

`auto x(y)` 和 `auto x{y}` 要求恰好一个表达式。编译器先推导 x 的类型，再按原有括号或花括号直接初始化，允许选用 explicit 复制或移动构造函数。`auto x = y` 仍按复制初始化处理，`auto x = {y}` 推导 std::initializer_list。通过 `auto& x{y}` 引用局部对象时会保留原对象身份。

编译期排序可以显式提供带 constexpr 调用运算符的比较器，写成 `std::sort(items.begin(), items.end(), Better{})`。只支持移动的记录示例见 compiler/tests/corpus/modern/constexpr_move_noncopyable_sort.cpp。

## 边界与诊断

常量求值暂不支持动态分配，以及涉及虚函数、析构的用户记录。查询自动返回类型时，分析局部声明和未丢弃的 return，检查不同语句的结果类型是否一致。if constexpr 只看选中分支，普通条件遍历两侧，但不执行函数内的赋值和调用。该路径同样服务于带捕获的 Lambda、decltype(auto) 和 std::invoke_result_t。结构化绑定和范围循环按成员类型及解引用结果推导，不执行 begin 或读取迭代器内容。见 compiler/tests/corpus/type_traits/invocable_statements.cpp 和 compiler/tests/corpus/type_traits/invocable_scopes.cpp。常量表可以保存函数引用和有静态存储期的数据引用成员。单独的 constinit 左值引用可指向静态对象。记录的普通赋值只支持丢弃结果的场景。常量求值遇到未初始化的读取、越界下标、修改只读对象、非恒定全局读取或未定义算术时会报告诊断。

每次独立求值最多消耗 100,000 步。同时活跃的求值操作另有 512 单位的嵌套预算。普通语句和标量求值占 1，运算符、调用表达式和实际调用函数各占 2，初始化占 3，持有迭代器及合成表达式的范围循环占 4，退出相应操作就释放。该限制考虑宿主栈使用量，函数指针、重载运算符等隐式调用路径同样计入。MinGW Release 的诊断测试使用 1 MiB 栈覆盖无限递归和正常递归。表达式、语句、寻址、初始化、记录传递、分配的局部单元和字符串解码都计入工作量。循环中反复声明同一个数组会累计计费。每个翻译单元缓存的 constexpr 数组及类对象合计最多 1,000,000 个单元。运行时 VM 的数据空间和指令预算另行计算。

compiler/src/cpp/constexpr.cpp 实现求值与对象存储。compiler/tests/corpus/constants、compiler/tests/corpus/constant_values、compiler/tests/corpus/constant_conversions、compiler/tests/corpus/constant_operators、compiler/tests/corpus/constant_pointers、compiler/tests/corpus/constant_lambdas、compiler/tests/corpus/constant_bindings、compiler/tests/corpus/constant_inheritance、compiler/tests/corpus/constant_captures 和 compiler/tests/corpus/constexpr_tables 提供可与原生编译器交叉验证的样例。compiler/tests/corpus/modern/constant_conversion.cpp 验证 consteval 转换。compiler/tests/cpp_test.cpp 另测方言规定的求值顺序及非法复制、转换、指针和引用等诊断。

## 常量求值中的限定符转换

`const_cast` 可以去掉对象视图上的 const。例如将普通局部变量绑定到只读引用后，可以恢复可写引用。对原本声明为 const 的局部对象或字段写入，常量求值会报错。运行时修改真正的只读对象属于源码层未定义行为。`reinterpret_cast` 不能出现在常量求值实际执行的路径上。

```cpp
constexpr int score(int n) {
    const int& view = n;
    const_cast<int&>(view) += 3;
    return n;
}
static_assert(score(4) == 7);
```

隐式指针转换、静态转换和重载选择检查多级限定。可以把 `int**` 转成 `const int* const*`。转成 `const int**` 会留下一个可写的中间指针，允许它指向原本只读的对象，因此拒绝该转换。运行时，静态转换可以从公开且无歧义的非虚基类引用回到派生类引用，调用方须保证对象确实包含该派生类子对象。脚本整数为单个 64 位单元，宿主 C++ 中对照地址和整数往返时需选择足够宽的整数类型。

验证程序位于 compiler/tests/corpus/casts。

## 函数引用

具名函数以及解引用的函数指针在引用绑定和类型查询时保留函数左值身份。按值传参、按值 auto 推导和标量比较将其转换为函数指针。求值器用同一符号表示函数和其地址，局部函数引用不占用数据对象的存储，也不会因引用变量离开作用域而使目标失效。

compiler/tests/corpus/constant_callbacks/references.cpp 和 compiler/tests/corpus/constant_callbacks/reference_templates.cpp 检查按引用与按值推导、通过参数调用、条件选择返回函数引用、局部引用及取地址。不同函数地址之间的比较另在运行时检查，避免 GCC 13 启用 UBSan 后拒绝此常量表达式。

引用成员、简单捕获中的函数引用和 constinit 函数引用都能保存函数符号。简单捕获 `[f]` 和 `[&f]` 均保留对原函数的引用，初始化捕获 `[g = f]` 按值推导为函数指针。函数的右值引用用作调用或转换结果时仍产生左值。对象中的代码地址按字段布局登记重定位，链接两份相同的策略时，每份都能绑定到各自导入的函数。

compiler/tests/corpus/constant_callbacks/reference_fields.cpp、reference_captures.cpp、reference_overloads.cpp 和 compiler/tests/object_test.cpp 覆盖重载选择、数组中的引用、闭包离开定义作用域及两份策略连续多次调用导入函数。

## 静态引用

命名空间和类的静态 constexpr 引用在声明处绑定。函数目标保留符号，数据目标保留原对象、下标范围和成员偏移。引用链最终指向同一份存储，只在有运行时用途时生成对应单元。通过 constexpr 引用可以在运行时修改目标可写的全局对象，但不能在常量表达式中读取其值。

静态引用直接绑定临时对象或它的成员时，编译器为完整对象保留单独的存储。函数间接返回的临时对象引用不会因此延长寿命。只读引用指向可写临时对象的字段时，绑定不能使整个临时对象成为可读常量。

静态聚合对象用花括号直接初始化引用成员时，可延长相应临时对象及其直接拥有的子对象的寿命。复制聚合对象只复制引用，圆括号初始化、经构造参数转交的临时对象和返回语句都不能借此延长寿命。成员和捕获统一按原对象与偏移重定位，重复链接同一个策略的两个实例仍各自持有独立的状态。

对 `constexpr const T& r = T{3}` 的成员读取，GCC 13 与 Clang 18/21 有分歧。此处选择 Clang 的行为。对 `constexpr V v = V{3}` 中绑定到引用成员的临时对象，沿用直接构造语义，与 GCC 一致。回归见 compiler/tests/corpus/constant_references 和 compiler/tests/object_test.cpp。

## mutable 成员

常量函数可以修改本次求值中新建对象的 mutable 成员，也可经 const 引用、数组和结构化绑定访问。静态常量中的这类成员仍有固定地址，但不能跨次常量求值读取其内容。普通字段仍可读。编译器按实际对象布局标记可变单元，指针、引用和成员指针指向同一个字段时遵守相同规则。标记只保存在编译器中。

复制普通记录按实际选择的构造函数检查读取。自定义构造函数若只读取固定字段，可以省略对可变缓存的复制。联合体的默认复制需要整个表示，若含 mutable 成员，不能从已经保存的常量对象复制。不同求值之间的区分也适用于函数体中已单独求值的 constexpr 局部常量。GCC 13 和 Clang 18/21 对后者有差异，这里保留 GCC 的限制。若需在本次求值内更新状态，可使用普通局部对象或 const 局部对象。

回归见 compiler/tests/corpus/constant_methods/mutable_state.cpp、compiler/tests/corpus/constant_copies/mutable_member.cpp 和 compiler/tests/corpus/constant_unions/mutable_alternative.cpp。

## 标量常量与对象地址

读取命名空间或类内的 constexpr 整数、枚举和浮点数时，函数体中的值直接进入 IR。只有传递地址、绑定引用、返回引用等需要对象身份的路径才要求全局存储。条件表达式选择的两个左值也需要保留各自地址。局部 static constexpr 标量保留静态存储，但直接读取同样使用常数。指针、成员指针和记录仍走重定位及对象初始化流程。

compiler/tests/cpp_test.cpp 中 scalarConstantUses 在 O0 检查直接读取不占全局单元、取地址只分配一次。compiler/tests/corpus/constants/identity.cpp 覆盖同值对象地址不同、跨函数引用、静态指针与引用初始化。以 21 位掩码为例，O2 可以将右移和按位与直接识别为一条 BFE。
