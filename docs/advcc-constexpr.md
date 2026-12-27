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
- 局部内建数组可读写，可用引用传给函数。下标只求值一次。范围 for 可按值读取标量，也可用引用访问元素。多维数组逐层写花括号，可以省略最外层长度。
- constexpr 数组和类对象可以作全局查表数据。全局对象在编译时生成单元序列，写入程序初始映像。字符串末尾有一个零单元。sizeof 按 VM 单元计数，类型查询本身不会执行操作数。字符约定见 docs/advcc-literals.md。
- 支持简单聚合、显式类型的构造表达式、constexpr 构造函数、成员默认值和返回标量或 void 的 constexpr 成员函数。成员按声明顺序初始化。类模板实例也可以使用这些能力。
- 普通局部变量只在这次求值中生效。编译器会拒绝未初始化的读取、越界访问、修改常量或外部对象、读取可变全局数据，以及在常量求值时调用普通函数。未执行的短路分支不会读取数据或产生副作用。

## 边界

求值器支持的对象操作少于运行时代码生成器。暂不支持通用指针、动态分配、跨调用返回引用或对象、按值复制类对象、继承、虚分派、自定义析构、引用成员、mutable 成员，以及重载的下标运算符。需要编译期查表时优先用内建数组。普通运行时表达式仍可使用前端已支持的相应特性。

每次独立求值最多消耗 100,000 步，嵌套求值最多 512 层。表达式、语句、寻址、初始化、分配的局部单元和字符串解码都计入工作量。循环中反复声明同一个数组会累计计费。每个翻译单元缓存的 constexpr 数组及类对象合计最多 1,000,000 个单元。运行时 VM 的数据空间和指令预算另行计算。

实现位于 compiler/src/cpp/constexpr.cpp，跨编译器对照用例位于 compiler/tests/corpus/constants 和 compiler/tests/corpus/constexpr_tables。
