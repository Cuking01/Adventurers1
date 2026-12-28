# advcc 的字符、字符串与用户定义字面量

脚本源码使用 UTF-8。**每个 Unicode 标量值占一个 64 位 VM 单元**，字符串对象末尾另有一个零单元。字符字面量必须恰好包含一个标量值。例如 '冰' 的值是 0x51B0，'😀' 的值是 0x1F600，两者都只占一个单元。

~~~cpp
int main() {
    const char text[] = "冰" u8"\U0001F600" "\0" R"(a\n)";
    return sizeof(text) == 7 && text[0] == '冰' && text[1] == '😀'
        && text[2] == 0 && text[3] == 'a' && text[4] == '\\'
        && text[5] == 'n' && text[6] == 0;
}
~~~

这里显式写出的零和末尾的零各占一个单元。需要把包含内部零的字符串完整传给宿主时，应另传长度。宿主若需要 UTF-8 字节串，须先检查单元值并自行编码。

## 支持的写法

| 写法 | 约定 |
|---|---|
| 普通字符、字符串及 u8 前缀 | 同一种 char 单元。u8 沿用 UTF-8 源码拼写，解码后仍按标量存储 |
| R 与 u8R 原始字符串 | 保留反斜杠、引号及行内文本。分隔符最多 16 个字符 |
| 简单转义 | 支持引号、问号、反斜杠以及 a、b、f、n、r、t、v |
| 八进制和十六进制转义 | 反斜杠后读取 1 到 3 个八进制数字。反斜杠加 x 后读取连续的十六进制数字，至少一个 |
| Unicode 转义 | 反斜杠加 u 后恰好 4 个十六进制数字，加 U 后恰好 8 个 |
| L、u、U 字面量前缀 | 当前没有独立的宽字符类型，编译时报错 |

转义直接指定单元值。例如 "\xC3\xA9" 含两个非零单元，"é" 只含一个。解码会拒绝无效 UTF-8、代理码点 U+D800 至 U+DFFF 和超过 U+10FFFF 的值。编译器不进行 Unicode 规范化或字形分组。字母 e 后跟组合重音符号仍是两个标量，放进单引号会报错。上述检查只适用于字面量，脚本运行时的算术和强制转换仍遵循 VM 数值规则。

## 预处理与连接

1. 词法分析将 CRLF、CR 和 LF 统一为 LF。普通字面量中的反斜杠续行会被移除。原始字符串内容中的反斜杠与换行各保留一个单元。
2. preprocess 保留字面量的拼写。宏替换、字符串化、记号拼接和头文件包含照常执行。#if 中的字符常量使用同一套标量解码规则。#include 的头文件名由包含回调处理，不套用脚本字符串转义。
3. concatenateStrings 在解析前检查有效分支中的字面量，分别解码每个相邻字符串片段，再合并为一个普通字符串记号。因此 "\x41" "f" 得到 A 和 f，"\x41f" 则得到 U+041F。片段可以来自不同的宏或头文件。合并后的记号使用首片段的位置，解码错误仍指向出错的片段。
4. decodeLiteral 返回字符或字符串的内容单元。前端在构造字符串对象时补一个末尾零，初始化更长的 char 数组时继续补零。

接口声明位于 compiler/include/advcc/source.hpp，解码实现位于 compiler/src/literals.cpp，回归用例位于 compiler/tests/source_test.cpp。

## 用户定义字面量

自定义后缀须以下划线开头。先在全局或命名空间作用域声明对应的字面量运算符，再通过普通名字查找、using 声明或 using namespace 使用。下面的脚本把秒换算为逻辑帧，字符数以解码后的单元计。

~~~cpp
#include <cstddef>

namespace units {
constexpr int operator""_sec(unsigned long long seconds) {
    return int(seconds * 40);
}

constexpr std::size_t operator""_len(const char*, std::size_t n) {
    return n;
}
}

using units::operator""_sec;
using units::operator""_len;

static_assert(2_sec == 80);
static_assert("冰\0" "😀"_len == 3);

int main() {
    return 3_sec + int(R"(a\n)"_len);
}
~~~

| 表达式 | 运算符形参 | 传入的值 |
|---|---|---|
| 0xff_id、1'000_id | unsigned long long | 解析后的 64 位无符号数 |
| .5_sec、0x1.8p+1_sec | double | 解析后的 binary64 浮点数 |
| '冰'_code | char | 一个 Unicode 标量值 |
| "abc"_len、R"(a\n)"_len | const char* 和 std::size_t | 字符串首地址和内容单元数。长度包含显式写入的零，排除隐式末尾零 |

同一后缀可以按上表重载。编译器先检查是否有当前字面量类别的签名，再将表达式转换为普通调用。因此仅有整数版本的 _sec 不能接收 1.0_sec。负号在调用之后作用于返回值。运算符可以返回对象，也可以在运行时产生副作用。常量求值沿用普通 constexpr 函数的能力和限制。

脚本只有一种无符号整数类型和一种浮点类型。标准 C++ 的浮点字面量运算符要求 long double。跨编译器测试可用 `__ADVCC__` 分支分别声明 double 和 long double，并选择两端都能精确表示的输入。宿主的 char 数组长度按字节计算，含非 ASCII 字符时不能直接套用脚本的长度预期。

### 数字的原始拼写

脚本有时需要先检查位串宽度、进制和分隔符，再决定如何保存。前端现在能直接复用字符参数包、普通字符串和函数模板的实例化机制，无需扩充 VM 指令。数字先通过词法和进制检查，再按可见声明选择入口。

1. 当前类别有数值版本时，优先调用。数值超过 64 位或浮点范围时仍会报错。
2. 没有对应数值版本时，`const char*` 接收以零结尾的原始拼写。另一种写法是 `template<char...>` 加空函数形参列表。两种入口不能在同一作用域为同一后缀一起声明。
3. 两种入口都保留进制前缀、大小写、分隔符和指数符号，去掉后缀。外层负号仍然作用于调用结果。合法的超长数字无需先转换成机器数值，字符参数包沿用一般模板的 256 个实参上限。字符和字符串不会回退到这两个入口。

~~~cpp
template<char... Digits> constexpr int operator""_width() {
    return sizeof...(Digits);
}
constexpr int operator""_first(const char* s) { return *s; }

static_assert(0xA'7_width == 5);
static_assert(18446744073709551616_first == '1');
~~~

### 词法边界与限制

- 运算符名可写为 `operator""_sec` 或 `operator "" _sec`。使用时后缀须紧贴字面量，与前面的内容组成单个预处理记号。后缀自身不会再被当作宏展开。宏可用 ## 拼出这个记号。
- 多个相邻字符串先连接，再调用一次运算符。有后缀的片段必须使用同一后缀。例如 `"a"_len "bc"` 等价于 `"abc"_len`。
- 数字保留预处理记号的最长匹配规则。后缀末尾的 e、E、p、P 遇到紧邻的正负号会被读成同一记号，因此应写 `3_hp + 2`。要访问数字运算符返回的对象成员，可写 `(2_sec).ticks`。
- 不支持将内建数值后缀与自定义后缀叠加、C++20 类类型字符串模板、成员运算符或默认实参。#if 中不调用字面量运算符。

预处理后的原始记号保留后缀。literalSuffix 返回借用记号文本的视图，decodeLiteral 只解码内容。端到端用例位于 compiler/tests/corpus/user_literals。
