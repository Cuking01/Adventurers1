# advcc 的位域和空成员布局

每个 VM 地址对应 64 位单元。打包节点中的几个短整数时可以使用位域。把无状态的比较器或策略作为成员时可以使用 `[[no_unique_address]]`。这两种布局都由脚本编译器决定，不受宿主处理器的字节序、C++ 编译器或优化等级影响。

## 位域

```cpp
struct Header {
    unsigned left : 21, right : 21, parent : 21;
    bool red : 1;
};
static_assert(sizeof(Header) == 1);
constexpr Header node{3, 5, 9, true};
static_assert(node.right == 5 && node.red);
```

这个断言适用于 advcc。宿主编译器的 `sizeof` 通常以 8 位字节计数，宿主的 `unsigned` 位数也可能不同。

| 成员 | 单元内的位编号 | 取值 |
|---|---|---|
| left | 0 到 20 | 0 到 2097151 |
| right | 21 到 41 | 0 到 2097151 |
| parent | 42 到 62 | 0 到 2097151 |
| red | 63 | false 或 true |

- 非静态整数及枚举成员可声明位域。具名位域的宽度为 1 到 64 的整型常量表达式，支持模板参数。每个位域都完整落在某一个单元内。
- 连续位域从低位向高位排列，允许混用类型。放不下时从下一个单元的最低位重新开始。遇到普通成员时结束打包。联合体的每个候选成员都从单元 0 的最低位开始。
- 无名位域只保留位置。非零宽度参与上述布局，`unsigned : 0;` 结束当前单元的打包，不额外分配空单元。无名位域不占用聚合初始化列表或结构化绑定中的元素。
- 写入时先按声明类型转换，再保留低位，其他成员的位不变。读取有符号类型时按位宽作二进制补码符号扩展，枚举取决于底层类型。`bool` 先归一为零或一。
- 位域作为左值支持复合赋值、前后自增减以及条件表达式中的选择。读取窄于 64 位的无符号整数位域做算术时可提升到有符号整数。`auto` 复制和未加括号的 `decltype(obj.field)` 保留声明类型。
- 位域没有独立地址。对位域表达式取地址、形成数据成员指针、使用 `sizeof`、绑定可写左值引用、按引用捕获或直接传给 `std::move` 会报错。要查询类型大小可以写 `sizeof(decltype(obj.field))`。绑定常量左值引用时生成单独的临时副本，后续修改原字段不改变该副本。
- 对相邻位域分别检查常量求值中的初始化状态及 `mutable` 限制。对某一位域赋值不会让同一单元里其他尚未初始化的成员变成可读。

窄字段不会对数值溢出主动报错。需要用字段保存 VM 地址的库应先检查所支持的地址范围。例如上面的三个索引可以保存 0 到 2097151，空地址 0 不可作为有效节点。需要更大的地址时应改用更宽的节点格式。

## 空成员

```cpp
struct Less final {
    bool operator()(int a, int b) const { return a < b; }
};
struct Queue {
    int length;
    [[no_unique_address]] Less less;
};
static_assert(sizeof(Queue) == 1);
```

该属性只适用于非静态、非位域的数据成员。标注的空类成员可与其他成员或基类共享单元，包括 `final` 空类。标注非空类时保留完整大小，不复用尾部填充。普通空成员仍占独立空间，完整空对象至少占一个单元。

布局会为同时存活的同类型空子对象保留不同地址，检查范围包括间接基类、嵌套成员和数组元素。复用地址只影响存储，构造、复制、赋值和析构仍逐个执行。空对象的初始化不会覆盖同地址的其他成员。

## 跨编译单元及验证

各编译单元应使用同一份类型声明。对象接口记录成员单元偏移、位偏移、宽度和空成员属性，链接时可识别总大小相同但打包不同的声明。改变布局后重新生成相应的 .o 和 .a。

compiler/tests/corpus/modern 下的 bit_field 和 no_unique 系列覆盖与原生编译器可比较的行为。compiler/tests/archive.py 另外检查脚本单元大小、跨编译单元传值、布局冲突和动态选择位域。compiler/tests/diagnostics_test.cpp 检查非法声明及引用。

## 优化待办：合并同一单元的连续位域写入

低优先级，不阻塞 UnitId 接入。将下例保存为 build/unit-id.cpp，运行 `build/advcc/advcc -O2 -S build/unit-id.cpp`。SYS 只用于让整个单元可观察，无需运行或注册该编号。

```cpp
struct UnitId {
    unsigned slot      : 4  = 0;
    unsigned reserved0 : 28 = 0;
    unsigned side      : 1  = 0;
    unsigned reserved1 : 31 = 0;
};
static_assert(sizeof(UnitId) == 1);

unsigned decide() {
    UnitId u{};
    return __builtin_sys(1, &u, 1);
}
```

- a014514 的 O2 在 SYS 前生成四条 AND。四个掩码按位与后为零，目标是单条 MOV 写零。统计不含 LEA、SYS 和 RET。另测全常量初始化、初始化后覆盖字段和运行时传入槽位与阵营。
- 可从前端合成整单元初值，或在 IR 合并连续掩码和位插入。部分覆盖必须保留其余位，重叠写入以最后一次为准，保留表达式求值、副作用和中间可观察的读写。
- 验收时在 compiler/tests/codegen.py 增加回归，对照 O0、O1、O2 的结果。复测红黑树及 gc16、gc32 的静态指令数与执行费用，按实测记录收益。
