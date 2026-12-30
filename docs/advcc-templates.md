# advcc 模板与参数包

## 展开与折叠

```cpp
template<class F, class... T>
int best(F score, const T&... entries) {
    int result = 0;
    auto consider = [&](int n) { if (n > result) result = n; };
    (consider(score(entries)), ...);
    return result;
}

int main() {
    return best([](int x) { return x * 2; }, 3, 9, 4);
}
```

参数包可包含零个元素。类型、整型、结构化类和 auto 非类型模板形参支持参数包。函数形参可用值、指针和引用形式，包括 `Ts&&... args` 加 `std::forward<Ts>(args)...`。也可用 C++20 的 `auto&... args`。支持从函数尾部形参、类模板实参列表推导包，以及类模板偏特化中的尾部展开。函数参数列表、调用实参、列表初始化和模板实参可以展开。用 `sizeof...(T)` 或 `sizeof...(entries)` 读取数量。

折叠表达式支持一元和带初值的二元左右折叠。比如 `(... - x)` 对三个元素求 `(x0 - x1) - x2`，`(x - ...)` 则求 `x0 - (x1 - x2)`。内建逻辑运算保留短路，逗号从左到右求值。空包的一元折叠只支持逻辑与、逻辑或和逗号，依次得到 true、false 和 void。算术折叠若允许空包，请写成 `(0 + ... + x)` 一类带初值的形式。

## 实现与边界

模板定义保留词法作用域和令牌，选定类型或数值后重新解析并缓存实例。每个包元素对应一个内部类型别名、常量或形参名，包括引用折叠后的完整类型。展开时优先处理内层展开所属的名字。折叠按指定结合顺序生成普通二元表达式树，沿用已有短路、重载及常量求值逻辑。相关实现位于 compiler/src/cpp/templates.cpp、compiler/src/cpp/deduction.cpp 和 compiler/src/cpp/packs.cpp。

每组形参最多一个参数包。函数形参包、类模板和别名模板的参数包仍须位于末尾。函数模板允许在模板参数包之后声明能从调用中推导或带默认实参的形参。例如下面的 R 在确定 Args 后推导，SFINAE 条件可以检查整组参数。

```cpp
#include <type_traits>
template<class T, class... Args, class R = std::decay_t<T>,
         std::enable_if_t<std::is_constructible_v<R, Args...>, int> = 0>
R construct(Args&&... args) {
    return R(static_cast<Args&&>(args)...);
}
```

调用者显式给出的剩余模板实参仍属于包。下例中可以写 apply<int>(f, 2)，int 进入 Args，F 从 f 单独推导。每个包后形参的多次推导结果必须一致，未推导到的部分按声明顺序计算默认值。包长变化不会挪动已推导的 F。不同回调类型使用独立的模板实例、静态局部变量和外部链接名称。

```cpp
template<class... Args, class F>
auto apply(F&& f, Args... args) {
    return static_cast<F&&>(f)(args...);
}
```

函数普通参数的默认值后可以跟展开的函数参数包。带默认值的模板形参也会参与推导，调用时推导出的类型优先。验证见 compiler/tests/corpus/packs/tail_deduction.cpp、compiler/tests/corpus/packs/tail_identity.cpp、compiler/tests/corpus/packs/tail_defaults.cpp、compiler/tests/corpus/packs/tail_sfinae.cpp 和 compiler/tests/corpus/packs/tail_redeclare.cpp。

同一模式里同时展开的包必须等长。模板模板形参和对应推导见 docs/advcc-template-template.md。尚未覆盖完整的重载偏序和任意表达式的 SFINAE。多个可行的类偏特化可能报告歧义。C 式省略号函数不受支持。

每个包最多 256 个元素，单个翻译单元最多生成 100 万个展开令牌、4096 个模板实例，模板实例化深度上限为 64。普通解析、常量求值以及最终 VM 程序仍有各自的限制。回归样例位于 compiler/tests/corpus/packs 和 compiler/tests/corpus/modern/auto_pack.cpp。

## 运算符模板

成员函数模板可以定义下标、调用、赋值、算术等重载。自由运算符模板和普通函数模板都能按参数的关联命名空间查找。常量求值和运行时选择共用实例化缓存，实参转换同样好时优先普通函数。同名成员运算符和自由运算符会一起参与重载选择。把接收对象和自由函数首个参数比较，再比较其余参数。候选必须在每个位置都不输且至少有一项更好，或者在同等转换下由非模板优先和模板偏序选出。先选中再检查访问权限和删除标记。模板偏序将具体的接收对象类型放在成员形参前面，支持普通类和带实参的类模板。验证见 compiler/tests/corpus/operator_templates 和 compiler/tests/corpus/constant_operators。

二元运算符接收引用时能读写原操作数。按值接收的标量保留左操作数求值时的值。复合赋值先计算右侧再计算左侧，每个操作数只执行一次。GCC 13 在带副作用的复合赋值上出现过优化级别间的差异，这项在 compiler/tests/cpp_test.cpp 独立断言，并用 Clang 18 和 21 对照。花括号和无类型重载名仍有额外限制。这里没有补齐全部内建候选及 C++20 比较重写规则。

可运行以下命令同时比较隐式接收对象、继承、引用限定、指针左值及模板偏序。原生编译器先用 requires 检查表达式，再在双方判定一致时检查 advcc 的编译期和运行时结果。GCC 13 和 Clang 18 对 3168 组中的 2935 组一致，剩余 233 组单独计数。

```sh
python3 compiler/tests/operator_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++-18
```

## 变量模板初始化

可以省略普通零初始化变量的初始化器，也可以使用等号、花括号，或用圆括号包住字面量、非类型参数和 Lambda 等表达式。仍可能是函数声明的圆括号形式按函数模板解析，有歧义时可用花括号。不同实参组合各有自己的静态存储。见 compiler/tests/corpus/function_templates/variable_init.cpp。

在模板默认实参里通过别名查找成员，例如 `Plain<T>::points`，若代入后类型为 int，这个候选会因替换失败退出重载选择。枚举可以经别名查找枚举项。见 compiler/tests/corpus/function_templates/value_defaults.cpp。

## 依赖前序类型的数值参数

支持 `template<class T, T N>` 和 `template<class T, T... Values>`。T 可以是允许的整型、枚举、函数指针、成员指针或结构化类。通过直接以类模板实例为右侧的别名，可以推导重排过的形参和末尾参数包。

用 `Queue<N>` 匹配 `template<unsigned> struct Queue` 的实例时，N 的值和它的类型 unsigned 一起参与推导。若其他位置把同一个 T 推成 int，这个候选便不匹配。数组长度的处理不同，`int (&)[N]` 先给出 N，只有其他位置都没确定 T 时才推为 size_t。两条规则都适用于函数模板及类模板偏特化。后面的数值形参也可以用 `decltype(N)` 指明与前一个实参相同的类型。

utility 中的 std::integer_sequence 和 std::index_sequence 使用这些规则。make_integer_sequence、make_index_sequence 递归生成前半段，再复制并平移得到后半段，奇数长度再补最后一个下标。这样 256 项也能在模板深度限制内生成。index_sequence_for 以给定类型数为长度。

## 结构化类作非类型模板实参

```cpp
struct Pos { int row, col; };
template<Pos P> struct Cell {
    static constexpr int score() { return P.row * 10 + P.col; }
    static constexpr const Pos* address() { return &P; }
};
static_assert(Cell<Pos{4, 2}>::score() == 42);
```

支持显式类类型、auto、依赖先前类型的形参及参数包。实参可以是已有的编译期对象，也可以是明确写出类型的花括号表达式。能在解析时确定模板形参类型时，允许用非 explicit 的常量构造函数做隐式转换。形如 `template<Text Key>` 的声明可以从字符串字面量推导 `Text<N>`，保留结尾的空字符。对重载集和需要等待接收对象的成员模板，建议直接写出 `Text{...}`，这时解析器还没有唯一的目标类型。

可使用具有公开基类和公开非 mutable 字段的字面量类。字段允许数值、枚举、位域、嵌套的这类对象及其定长数组。闭包、联合体、多态类型、带显式析构函数的类以及含指针或引用的对象暂不接受。这个子集让对象的值可直接从常量求值结果恢复，不依赖重定位地址或活跃成员。

形参代表静态存储期的 const 对象。相同类型和值共享对象，即使来自不同模板、不同表达式或不同翻译单元。常量计算无需分配 VM 存储。运行时使用时按需生成全局对象，外部符号包含类型及全部规范化单元值。合并不依赖指针、哈希或翻译单元内的声明顺序。含内部链接类型的对象保留在各自的翻译单元。

类模板形参对象直接转传为同类型的另一个模板实参时会复用同一对象。普通的 constexpr 变量转为模板实参时仍需走拷贝初始化。若用户定义的拷贝构造函数会改变值，这两种操作可以得到不同结果。这里遵循 Clang 18 的语义，GCC 13 在匹配函数模板签名时可能多执行一次拷贝。单独回归见 compiler/tests/cpp_test.cpp。

实现和验证见 compiler/src/cpp/template_object.hpp、compiler/src/cpp/constexpr.cpp、compiler/src/cpp/object_file.cpp、compiler/tests/corpus/modern/class_argument.cpp、compiler/tests/corpus/modern/class_argument_nested.cpp、compiler/tests/corpus/modern/class_argument_text.cpp、compiler/tests/corpus/modern/class_text_key.cpp、compiler/tests/corpus/modern/class_key_conversion.cpp 和 compiler/tests/archive.py。

## 类模板实参推导

```cpp
#include <array>
#include <span>
#include <utility>

int main() {
    std::array values{3, 5, 8};
    std::span view{values};
    std::pair best{2, view[2]};
    return best.first * 10 + best.second;
}
```

上例返回 28。支持变量声明、临时对象、同类型复制、普通构造函数、简单公开聚合和显式编写的推导指引。指引可以写成 `template<class T> Box(T) -> Box<T>;` 或 `Box(double) -> Box<int>;`，返回类型必须指向同一个主模板。脚本头为 array、pair、span、optional 和 unexpected 提供了常用指引。

从同一主模板的实例复制时，假想的复制推导候选也参加重载选择。它能从基类推导，而且优先于同等匹配的普通构造指引。若用户写了同等匹配的 `Box(Box<T>) -> Box<Box<T>>`，这条指引优先。先比较转换等级和形参模式，再应用这些平局规则。选出类型后，还要单独检查实际初始化是否可行。

推导只考虑使用位置已经声明的指引。对普通聚合，在第一条用户指引之前仍可按字段推导。指引在主模板作用域内以非限定名声明，不允许函数体或 static、inline、constexpr 说明符。见 compiler/tests/corpus/ctad/copy_guide.cpp、compiler/tests/corpus/ctad/copy_base.cpp 和 compiler/tests/corpus/modern/aggregate_visibility.cpp。

类内可以用 `friend Reader<T>;` 或 `friend struct Reader<T>;` 只授权给指定特化。对于 `friend T;`，代入非类类型时忽略这条授权。验证见 compiler/tests/corpus/ctad/friend_type.cpp。

推导时按表达式类型与值类别匹配形参，再选择具体特化并执行初始化。推导指引只有用于重载选择的签名，不会产生目标代码。仅为候选结果建立类声明。构造形参中的简单类型别名可以直接解析。查询其他嵌套成员或使用最终结果时才需要类定义，避免落选指引过早触发无关特化中的静态断言，见 compiler/tests/corpus/ctad/unused_candidate.cpp 和 compiler/tests/corpus/ctad/unused_alias_candidate.cpp。会改变状态的初始化实参仍只执行一次。常量求值器与代码生成器共享推导路径。

C++20 的直接类模板别名也可以推导。例如 `template<class T> using Slot = Storage<T, 2, false>;` 中只有 T 参与推导。固定位置保留原类型与值，仍然影响构造函数的转换排序。类参数允许换序，别名默认实参在定义别名的作用域解析。按另一个对象复制推导或选用显式指引时，会核对所有固定位置和别名约束。花括号初始化会在比较候选指引之前排除不匹配的结果。支持类的直接别名，每个别名参数必须单独占用一个位置。暂不推导别名链、重复参数、嵌套变换和参数包。

回归见 compiler/tests/corpus/modern/alias_deduction.cpp、compiler/tests/corpus/modern/alias_deduction_mapping.cpp、compiler/tests/corpus/modern/alias_deduction_aggregate.cpp 和 compiler/tests/corpus/modern/alias_deduction_array.cpp。GCC 13 可作为这些用例的原生参考，Clang 18 尚不接受该语法。compiler/tests/corpus/vector/alias_deduction.cpp 还使用原生标准库的 vector 验证列表及数量构造，两者均可运行。切换为脚本头时 vector 是别名，只对支持别名推导的宿主重复这项验证。

脚本头为 vector、set、map 提供列表、迭代器区间和 from_range 的推导。set 与 map 共用树实现。map 的内部约束排除只供 set 使用的占位类型，因此一组 pair 可以推导出 set<pair<...>> 或 map<K, V>，而一组标量不会误推导为 map。map 从 pair<const K, V> 提取键时去掉 const。区间推导使用默认比较器，若要在这些构造中自定义比较器，可显式写出完整容器类型。回归见 compiler/tests/corpus/tree/alias_deduction.cpp 和 compiler/tests/corpus/tree/alias_deduction_iterators.cpp。

外围类的模板实参已经给定时，也能推导内层类的模板实参。例如 `Team<int>::Slot entry(5, 3.5);` 可以从 `Slot(int, U)` 得到 `U = double`。内层类的可见性与显式写出模板实参时相同。外围类型依赖模板形参时，声明可以写作 `typename Team<T>::Slot entry(score);`。

可以从主模板的直接构造函数、带独立模板头的构造函数和简单聚合成员列表收集隐式候选。直接给类形参起的 using 或 typedef 别名可参与推导。选出类特化后在类内解析构造函数的形参类型，支持私有别名以及依赖嵌套类型的别名，见 compiler/tests/corpus/ctad/class_alias.cpp。构造函数模板的参数参与推导，但只有类模板自身的参数会成为结果类型的一部分。形参 T&& 中的 T 来自类模板时按右值引用处理，来自构造函数模板时支持转发引用。尚未覆盖类参数包后再带单独构造模板头、带基类或复杂声明的聚合、限定别名模板推导、嵌套裸花括号实参及完整的指引偏序。遇到这些形式请给出明确的类型参数或推导指引。实现位于 compiler/src/cpp/ctad.cpp，验证见 compiler/tests/corpus/ctad、compiler/tests/corpus/modern/ctad_aggregate.cpp 和 compiler/tests/corpus/modern/ctad_span.cpp。

## 依赖表达式类型的模板实参

`decltype(x)` 取得名字的声明类型，`decltype((x))` 保留表达式的值类别。如果需要先推导局部 auto 变量、确定成员的 const 限定或检查函数调用，前端先保留模板及其参数，在相应词法作用域中查询类型。只有类型确定后才进行特化匹配和实例复用。查询表达式不会在 VM 中执行。

函数签名里的待定 decltype 可以再次实例化模板。编译器分批登记声明，在解析内层签名时只登记新依赖。如果常量求值已提前生成某个函数实例，查到它时可直接登记。这样嵌套迭代器的外层解引用能使用内层已经确定的引用类型。验证见 compiler/tests/corpus/decltype/nested_dereference.cpp 和 compiler/tests/corpus/views/reverse_nested.cpp。

例如，compiler/tests/corpus/decltype/query_variable.cpp 中的 `points<decltype(read())>` 与 `points<int>` 共用一个变量，即使 read 有副作用，作为 decltype 操作数时也不会增加调用次数。compiler/tests/corpus/decltype/nested_template.cpp 覆盖函数实参、别名、类型特征及嵌套的 typename。

实例化仍有阶段限制。数组边界、非类型模板实参等必须在解析时计算的位置，不能依赖尚未推导的局部 auto 对象。需要通过这类值确定类型时，可以把逻辑放进以该对象为实参的函数模板，让函数体使用已确定的模板参数。

## 模板偏序

普通函数、成员函数、取重载函数地址和推导指引在参数转换等级相同时比较形参模式。类模板的多个偏特化也会经过双向匹配。例如 `f(T*)` 能用一个参数替代 `f(T)` 中的 T，反过来，任意 T 无法保证是指针，所以指针版本更具体。两个模式都出现同一个形参时，替换结果必须保持一致。选择的版本必须优于每个其他可行版本，声明顺序不能打破歧义。

支持的模式包括常见具名类型、指针、引用、const、嵌套类模板和尾部包。复杂函数声明符、依赖表达式、任意别名展开和概念约束的排序没有实现。无法比较时保留歧义诊断。实现位于 compiler/src/cpp/template_order.cpp，用例位于 compiler/tests/corpus/ordering。

## 基类与构造

基类列表和构造初始化器可展开参数包，包括 `struct Row : Cell<T>...` 和 `Row(T... v) : Cell<T>{v}... {}`。空包可以不贡献基类。构造和析构沿用原有的基类次序，重复直接基类、final 类和虚基类仍会诊断。见 compiler/tests/corpus/packs/base_specializations.cpp 和 compiler/tests/corpus/packs/base_lifetime.cpp。

CTAD 的隐式指引中，如果 T 是当前类的模板参数，构造函数的 T&& 是右值引用。显式编写的指引有它自己的模板参数，仍允许以转发引用推导出左值引用。

## 合并基类重载

```cpp
template<class... F> struct Score : F... {
    using F::operator()...;
};
template<class... F> Score(F...) -> Score<F...>;

int main() {
    int bonus = 8;
    auto score = Score{[](int hp) { return hp + 1; },
                       [bonus](double mp) { return int(mp * 2) + bonus; }};
    return 100 * score(4) + score(3.5);
}
```

示例返回 515。运行时可以用一条或多条 using 声明合并普通函数、成员模板、运算符和 Lambda 的调用运算符。先比较实参与隐式对象的限定，再按选中的基类偏移调整 this。选择阶段无需生成转发函数，也不会调用未选中的闭包。基类使用 protected 或私有继承时，可以通过公开的 using 声明调整可见性。

派生类同签名的成员隐藏原声明。两个兄弟基类的等价候选仍有歧义。测试还覆盖重载赋值、虚调用、可变与只读闭包，位于 compiler/tests/corpus/using_methods。重复的类型别名遵循当前方言的名字查找规则。

## 选择基类数据成员

```cpp
struct Basic { int score = 1; };
struct Bonus { int score = 9; };
struct Pick : Basic, Bonus {
    using Bonus::score;
    constexpr int total() const { return Basic::score + score; }
};
static_assert(Pick{}.total() == 10);
constexpr int Bonus::* bonus = &Pick::score;
```

`using Bonus::score;` 在派生类中引入原字段的名字，受这条声明所在的访问级别约束。它不增加字段、不改变构造或析构顺序。普通读写、引用成员、mutable、数组、默认成员初值、Lambda 捕获 this 与常量求值使用相同的子对象位置。指向成员的指针保留原始声明类，转换成 `int Pick::*` 时才加上基类偏移。没有对象时也可以用 `sizeof(Pick::score)` 和 `decltype(Pick::score)` 查询。

不能将两个不同基类的同名字段一起导入。若同一个声明类有多个非虚子对象，仅导入名字仍无法指定具体存储，访问时要显式选择唯一的基类路径。这一功能限于非静态数据成员，静态数据仍可用声明类限定名。见 compiler/tests/corpus/using_methods/fields*.cpp。

## 继承构造函数

```cpp
struct Rule {
    int score;
    explicit constexpr Rule(int n, int bonus = 2) : score(n + bonus) {}
};
struct Pick : Rule {
    using Rule::Rule;
    int limit = score + 1;
};
static_assert(Pick(4).limit == 7);
```

可以从一个或多个直接基类继承构造函数，包括构造函数模板。派生类可以再向下传递这些候选。构造时保留原声明的访问权限、explicit、删除标志和默认实参。派生类自己的同签名构造函数优先，来自不同基类的等价候选会产生歧义。复制和移动仍按派生类本身的规则处理。

实参只求值一次。选中的基类直接使用已构造的参数，其他基类和成员按声明顺序初始化。构造函数按值接收的对象参数在整个构造调用结束时销毁。其余子对象无法默认初始化时，该继承构造函数不可用，类型查询也返回假。测试见 compiler/tests/corpus/using_methods/constructor*.cpp。

仍沿用非虚继承和现有模板推导的限制，不支持从继承的构造函数自动生成派生类模板的推导指引。

## 函数显式特化

```cpp
template<class T> int score(T x) { return x.hp; }
template<> int score<int>(int x) { return x + 20; }
```

按实参推导和模板偏序查找主模板，再核对替换后的完整签名。这里 score<int> 可以调用，不需要整数提供 hp 成员。特化可省略能推导出的模板参数，也可显式列出部分或全部参数。支持非模板类的成员模板在类外特化。默认函数实参来自主模板，普通非模板重载仍参与正常比较。特化的静态局部变量在不同调用点共用存储。

类模板的成员函数模板可以同时固定外围参数和函数参数。例如 `template<> template<> int Policy<int>::score<double>(double n) const` 选择 `Policy<int>` 中对应的只读成员。外围类由偏特化产生时也写两个空模板头。若外围类已经有自己的完整显式特化，针对这份类体声明的成员模板写一个空模板头即可。支持静态成员、调用运算符和引用限定符，形参及函数体可使用外围类的注入类名。

普通成员本身没有模板参数时，只用一层模板头，例如 `template<> int Score<int>::read(int n) const`。这会保留原声明的访问级别、默认实参、静态属性和虚函数槽，替换尚未实例化的函数体。常量求值或显式实例化已经要求原定义时，再提供特化会报错。当前要求 constexpr 限定与原声明一致，不支持用此形式特化构造、析构或转换函数。样例见 compiler/tests/corpus/member_specialization。

可以在头文件里声明函数特化，在一个实现文件里定义它。单独声明不会展开主模板的函数体。非 inline 的特化按强定义链接，包括类模板普通成员的特化。已经实例化的参数组合不能再次特化。由于运行期函数体在翻译单元解析后才生成，延迟到代码生成的调用不会触发完整的 C++ 声明次序诊断。请将特化放在第一次使用之前。部分特化仍限于类模板。样例位于 compiler/tests/corpus/function_specialization。

## 显式实例化声明和定义

可以在模块里主动指定需要检查并生成的函数模板实例。即使当前策略从未调用它，也会检查函数定义和语义。常用形式如下。

```cpp
template<class T> struct Policy {
    template<class U> int score(U n) const { return int(n) + 1; }
};
template int Policy<int>::score<double>(double) const;
```

普通函数模板和成员函数模板共用实参推导和签名匹配。可省略能够推导的实参，成员的 const 和引用限定符需要与声明一致。已有调用、取址和显式实例化共用同一份函数及其静态局部变量。已显式特化的组合保留特化定义。同一个组合最多写一次显式实例化定义，函数模板可以先声明再在同一翻译单元内补上实现。

可写 `template struct Slot<int>;` 或 `template class Team<int>::Slot<double>;` 请求一份类模板实例。编译器检查此处已定义的非模板成员函数，包括构造、析构和私有成员。默认生成、已删除、仅声明及 consteval 成员不额外生成函数体。成员函数模板需要另给实参。普通成员也可以单独写成 `template int Slot<int>::read(int) const;`，此时不会强制展开其他成员。请避免重复请求整类和其中同一份成员。暂不支持单独对构造、析构或静态数据成员写显式实例化。

若多个翻译单元使用同一个实例，可以在头文件中写显式实例化声明，把定义集中到一个实现文件里。

```cpp
// policy.hpp
template<int N> int score(int n) { return n + N; }
extern template int score<2>(int);

// policy.cpp 在包含上面的头文件后提供定义
template int score<2>(int);
```

在调用方，实际调用或保存函数地址才会形成外部引用。实现方的 .o 可以直接链接，也可打入 .a 按需取出。声明可重复，也能在同一文件中再给出显式实例化定义。外部声明不适用于内部链接的函数。调用方若需要推导 auto 返回类型或做常量求值，仍须能看到相应定义。

`extern template struct Slot<int>;` 覆盖此处已定义的普通成员函数。编译器仍保留类布局以及需要参与重载选择的声明。成员函数模板另行指定。此机制不控制静态数据成员的实例化，也不支持请求生成 consteval 函数。链接后优化仍可删除不可达函数。验证见 compiler/tests/corpus/explicit_instantiation、compiler/tests/object_test.cpp 和 compiler/tests/link_differential.py。

## 依赖类型的替换失败

```cpp
#include <type_traits>
template<class T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
int weight(T n) { return int(n) * 2; }
template<class T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
int weight(T n) { return int(n * 5); }
```

函数候选的返回类型、默认模板参数和依赖别名中的嵌套类型查找失败时，可以排除该候选。类偏特化可以用 void_t 检测嵌套类型。失败的别名实例单独标记，重复查询不会误判成递归实例化。替换阶段结束后，函数体中缺少类型和被实例化的类自身定义有误仍然直接报错。

这是 SFINAE 的类型查找子集。任意 decltype 表达式、访问控制、非法构造、完整的两阶段查找等不保证按 ISO C++ 的替换规则排除候选。样例位于 compiler/tests/corpus/substitution。

## 嵌套模板

类内可以定义别名模板、嵌套类模板和有初始化器的静态变量模板。模板的查找保留外围类的模板实参。每组外围和内部参数共享自己的静态变量。比如 Store<int>::calls<double> 与 Store<double>::calls<int> 相互独立。

在依赖类型中可用 `typename T::template Rebind<int>` 引用成员别名。普通类的嵌套类模板可以先在类内声明，再在所属命名空间或其外围命名空间定义、偏特化和显式特化。

```cpp
struct Attack {
    template<class T> struct Scale;
};
template<class T> struct Attack::Scale {
    static constexpr int adjust(T n) { return int(n); }
};
template<> struct Attack::Scale<int> {
    static constexpr int adjust(int n) { return n * 2; }
};
static_assert(Attack::Scale<int>::adjust(4) == 8);
```

嵌套模板保留原声明的访问级别和默认模板参数。类外定义可以通过外围类的别名书写，类体可引用外围类中的私有成员。同一特化的指针和类型别名可以早于类体，按值使用则要求有完整定义。显式特化写在类外，且应先于要求完整类型的首次使用。

外围是类模板时，可在两个模板头后定义成员类模板，或为该成员写偏特化。

```cpp
template<class Value> struct Weight {
    template<Value N> struct Scale;
};
template<class T> template<T Factor>
struct Weight<T>::Scale {
    static constexpr T apply(T n) { return n * Factor; }
};
static_assert(Weight<int>::Scale<3>::apply(5) == 15);
```

外层限定名必须按声明顺序列出主模板的形参，尾部参数包写成 `Ts...`。两个模板头均可改名，默认实参仍在原声明的环境中解释。编译器先绑定外层参数，再解析内层模板头，因而上例的 Factor 会得到具体类型。此前已经实例化的外围类也会补上内层定义。外围类的全特化和偏特化各自声明自己的成员。

同时固定外围和内层实参时，给两个模板头都写上 `template<>`。例如下面的定义只改变 `Weight<int>::Scale<4>`，其余组合沿用原模板。

```cpp
template<> template<> struct Weight<int>::Scale<4> {
    static constexpr int apply(int n) { return n * 4 + 1; }
};
static_assert(Weight<int>::Scale<4>::apply(5) == 21);
```

若 `Weight<int>` 本身已有独立的显式特化类体，它重新声明的成员模板只需一层模板头。外围类取自偏特化时，成员的完整显式特化仍需两层。

主模板和偏特化实例先确定普通成员函数的声明，等调用、返回类型推导或常量求值需要函数体时再补全。这样，外围类的使用可以早于内部类模板的定义或特化，只要此时尚未用到相关函数体。普通成员仍按非模板重载参加比较。延后保存的成员函数体计入展开预算，补全时受模板递归深度限制。显式特化的类体和构造、析构等特殊成员仍在定义类时直接解析。延后解析不会完整诊断未选成员函数体中的非依赖错误。

内层的依赖形参在外围类实例化时检查。扫描外围类声明和为不同实例重放成员定义共用模板展开预算。当前支持一层依赖的外围主模板。暂不支持仅固定外围类型后整体改写内层主模板、在类外为整族外围偏特化定义成员或任意层级的依赖模板消歧。见 compiler/tests/corpus/nested_templates。

## 模板中的 if constexpr

实例化时已经可以确定条件时，解析器会先选定分支。两个分支仍要符合语法、词法作用域和标签规则。在未选中的分支内，依赖的嵌套类型、别名模板、变量模板、数组边界和非类型模板实参无需有对应的实例。选定的结果供常量求值、返回类型推导和运行时代码生成共用。

```cpp
#include <type_traits>
template<class T> constexpr int score(T item) {
    if constexpr (std::is_same_v<T, int>) {
        return item;
    } else {
        using Value = typename T::value_type;
        Value bonus = 3;
        return item.strength + bonus;
    }
}
static_assert(score(9) == 9);
```

仍需等待局部 auto 推导或函数上下文的条件留给后续阶段求值。这时某些在解析阶段就需要具体类型或数值的声明，仍可能在未选分支中被过早检查。对未选分支内非依赖名的诊断也尚未覆盖完整的两阶段查找。测试位于 compiler/tests/corpus/discarded。

## 函数模板的前置声明

普通函数模板可以先声明再定义。原型足够完成重载选择、decltype 探测和取址。编译器保留已实例化签名的身份，读到定义时为它补上延迟解析的函数体。只在未求值操作数中使用的声明允许缺少定义。运行时调用或实际存储的回调地址最终需要可用的实现。

```cpp
template<class T> T step(T value, T delta = T(1));
constexpr auto advance = &step<int>;
template<class U> U step(U x, U n) { return x + n; }
int main() { return advance(2, 3) + step(4); }
```

模板参数名和常见形参名可在定义中改变，函数默认实参留在首次声明中。重新声明不能添加或重复函数默认实参。支持相互递归、在主模板定义前显式特化、常见尾置返回类型和简写模板。复杂依赖表达式按参数改名后的记号比对，未覆盖完整的等价判断和普通函数模板的跨命名空间定义。如果只有函数模板声明，另一个翻译单元需要提供对应的实例或已声明的显式特化。常规的隐式实例化仍建议把定义放在头文件里。

## 类外成员函数模板定义

非模板类和完整显式特化类中的成员函数模板可在类外定义。签名和访问权限来自类内声明，函数体使用定义处的参数名。static、构造函数的 explicit 只写在类内。成员默认实参保留，重载、常量求值以及定义出现前的取址共用原声明。

```cpp
struct Policy {
    int bonus;
    template<class T> int score(T) const;
};
template<class Points> int Policy::score(Points x) const {
    return int(x) + bonus;
}
```

限定名必须指向直接声明此成员的类。支持简单嵌套类、命名空间、常见成员类型别名、构造函数模板、调用运算符和引用限定符。返回类型及形参建议沿用声明中的写法。验证见 compiler/tests/corpus/member_definitions。

外围类是主模板时，类和成员函数各写一层模板头。定义可以分别改名，甚至交换同一对名字。两层形参按位置对应。函数默认实参和模板默认实参保留声明处的名字绑定。例如声明中的 `int bonus = base + N` 用到了全局常量 N，类外定义把模板参数改名为 N 后，该表达式仍读取原来的全局常量。点号、箭头或作用域限定符后的成员名也不会随形参改名。

```cpp
template<class T> struct Policy {
    T base;
    template<class U> T score(U x, T bonus = T{1}) const;
};
template<class X> template<class V>
X Policy<X>::score(V n, X bonus) const {
    return base + X(n) + bonus;
}
```

编译器先确认成员名确实在外围类中声明，等外围实参确定且同名重载收集完毕后再核对签名。已有的函数地址和显式特化仍指向原来的实例。内层模板头可用外层类型定义非类型形参，两层均可带尾部参数包。类内未声明的名字、增加的默认实参、重复定义和不匹配的已实例化签名会报错。两层模板头和已实例化成员的重放共用展开预算。

目前限定一层外围主模板，暂不支持为整族外围偏特化在类外定义成员。尚未用到的外围类的签名错误可能不会提前报告。验证见 compiler/tests/corpus/dependent_members。

## 静态作用域中的调用

在静态成员函数体内，`score(x)`、`Policy::score(x)` 都能选择静态成员模板。显式限定名从写明的类开始查找，继承路径仍需可访问。静态和非静态成员可同时参选，最终选中非静态成员时需要对象。无捕获 lambda 可以调用外围类的静态模板。

类模板中的静态常量可以调用类外定义的静态成员模板。首次实例化外围类前需先给出函数定义。编译器会在布局和成员模板匹配完成后计算依赖该函数的常量，暂不支持用这类值决定同一类的字段布局。普通类尚未完成定义时，不能执行依赖本类静态成员函数的常量初始化。未求值的分支不受此限制。验证见 compiler/tests/corpus/qualified_calls。

Clang 18 和 GCC 13 对先取址、后定义再经该地址常量调用的结果有分歧。advcc 允许在定义可见后常量调用，单独在 compiler/tests/cpp_test.cpp 检查，交叉验证使用 compiler/tests/corpus/function_templates/forward_table.cpp 的地址身份与运行时调用。

## 显式空实参

`obj.f<>()`、`C::f<>()` 和 `&C::f<>` 只考虑函数模板，包括可推导参数及带默认参数的模板。省略尖括号时普通重载也可参与选择。没有目标签名且同名组包含静态与非静态函数时需要明确指针类型。隐式对象的字段优先于外层同名函数模板。验证见 compiler/tests/corpus/member_templates。

## 条件 explicit

构造函数和类型转换函数可写成 `explicit(常量表达式)`。普通成员在解析声明时检查条件，模板按当前实例计算。条件为假时允许隐式转换，条件为真时保留直接初始化和显式转换。类模板推导收集构造签名时跳过条件内的括号，确定模板参数后再判断条件。这一轮没有扩展用户自定义推导指引的 explicit 语法。验证见 compiler/tests/corpus/modern/conditional_explicit.cpp 和 compiler/tests/corpus/modern/conditional_template.cpp。

## 从派生类推导基类模板参数

若函数形参直接写作 `Base<T>`、其引用或单层指针，普通匹配失败后，编译器沿实参的基类查找可用的类模板实例。直接匹配优先。每条继承路径中较近的匹配遮住更远的同类候选。固定模板实参参与筛选，例如 `Pair<int,T>` 可以从多个 Pair 基类中选出首项为 int 的一个。匹配路径不唯一时不能任意选择一个基类。

得到具体签名后仍要检查访问、基类子对象的唯一性和 const 限定。相同基类的可写与只读重载并存时，可写派生对象优先绑定可写的基类引用或指针。不同基类之间没有这项优先关系。额外的基类查找不递归应用到双层指针、内嵌模板实参或偏特化匹配。对应测试在 compiler/tests/corpus/function_templates/base_*.cpp 和 compiler/tests/corpus/template_template/base_*.cpp。

## 按目标类型推导转换函数

```cpp
template<class T> struct Weight { T value; };
struct Score {
    int n;
    template<class T> constexpr operator Weight<T>() const {
        return Weight<T>{T(n)};
    }
};
constexpr Weight<double> weight = Score{7};
static_assert(weight.value == 7.0);
```

构造、赋值、已知形参类型的传参和返回值可以提供目标。编译器先用目标匹配转换类型，再检查接收对象、可访问性和 explicit。这里只为推导和偏序保留类型模式，VM 调用约定没有新增参数。没有目标类型的内建算术不会凭空选择转换模板的类型。普通转换与模板匹配同样好时优先普通转换，多个模板再比较模式的特化程度。函数体仅在选中后实例化。

可以直接写 `value.operator int()`、`ptr->operator int&()`，或者在成员函数内写 `operator int()`。点名调用要匹配完整类型。直接绑定引用优先保留原对象，`T(expr)` 的 T 如果是引用别名，要求恰好一个表达式。常量求值仍检查原始存储是否可写。转换函数模板可在类外定义，外层是类模板时写两层模板头。不能带普通形参，不能是 static 或 virtual。取转换模板的成员函数地址需要目标签名，见 docs/advcc-conversion-definitions.md。显式实例化和显式特化仍未支持。

双宿主对照含 2944 组构造与隐式转换检查。GCC 13 与 Clang 18 在 2793 组上意见一致，advcc 通过这部分。其余组合涉及按值与按引用转换竞争、显式转换到临时对象及引用限定。特别是代理同时有 `operator T()` 和 `operator T&()` 时，直接构造目标类可能有两个不同结果。advcc 和 GCC 13 可通过复制构造函数的常量引用参数绑定引用，Clang 18 可选择按值转换。建议通过点名调用写出意图。日常回归选取其中 2080 组稳定判据，另见 compiler/tests/corpus/constant_conversions 和 compiler/tests/corpus/conversions。

## 枚举的运算符

例如状态位可以用枚举类表示。在枚举所在的命名空间中定义 `operator|`、`operator|=` 和 `operator~`，即可通过关联查找使用，无需在每个调用点转换成整数。前后置步进可以分别返回原对象的引用和旧值。常量求值与生成代码时采用相同的枚举候选筛选规则。

没有类操作数时，自由函数的至少一个形参必须匹配对应的枚举类型，允许经引用和顶层限定匹配。只有不相关的枚举重载时仍可使用内建运算。逻辑运算先按类型探测，只有选中重载才像普通调用一样求值两侧。回归用例位于 compiler/tests/corpus/constant_operators/enum_*.cpp。

## 逗号与逻辑运算符的回退

重载逗号支持成员、自由函数和折叠表达式。选中用户函数时，左右表达式从左到右各执行一次。没有可行重载时，内建逗号丢弃左操作数，保留右操作数的引用类别。对 `&&` 和 `||`，只有内建版本短路。候选有歧义、选中已删除函数或无法访问时仍报错。测试见 compiler/tests/corpus/constant_operators/comma*.cpp。

### 函数签名中的类型推导

偏特化可从 `R(Args...)`、`R(*)(Args...)` 和 `R(&)(Args...)` 分别推导返回类型及参数序列。支持空参数包、引用参数、引用返回类型、固定前缀参数和直接描述签名的别名模板。普通函数模板的回调形参也能推导这些类型。匹配后仍需用推导结果重新解析整个偏特化，检查固定参数是否一致。

成员函数模板可以在形参列表展开外层类已经绑定的参数包，例如在 `template<class F>` 成员中写 `void* state, Args&&... args`。推导时使用展开后的固定参数，解析函数体时保留原参数包名字以便转发。尚未覆盖任意层次的函数声明符、带限定的成员函数类型或非尾部待推导参数包。

验证见 compiler/tests/corpus/packs/function_signatures.cpp、compiler/tests/corpus/packs/callback_signatures.cpp 和 compiler/tests/corpus/packs/member_thunk.cpp。
