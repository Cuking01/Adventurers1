# advcc 预处理器

用 `advcc -E` 检查预处理记号。编译时使用相同的宏和包含规则。命令行的 `-D`、`-U`、`-I` 和 `-nostdinc++` 见 docs/advcc-cli.md。

~~~cpp
#define SCORE(base, ...) (base __VA_OPT__(+ (__VA_ARGS__)))
#define EMPTY()

#if defined(BOOST)
#define BONUS 10
#elifdef PENALTY
#define BONUS -2
#else
#define BONUS 3
#endif

int main() {
    return SCORE(5, EMPTY()) + SCORE(7, BONUS);
}
~~~

默认返回 15。提供 `-DBOOST` 时返回 22，只提供 `-DPENALTY` 时返回 10。第一项中的 `EMPTY()` 展开后没有记号，因而不会生成加号。

## 断言

包含 `<cassert>` 后，`assert(condition)` 在运行时求值一次，失败时触发 VM 故障并把调用行号作为 TRAP 代码。成功的断言可用于常量求值。定义 NDEBUG 后再次包含该头会禁用断言，条件不会被求值或参与语义检查。取消定义并重新包含即可恢复。命令行可用 `-DNDEBUG`，优化等级本身不会切换断言。

## 续行和记号拼写

采用 C++23 的续行规则。反斜杠和换行之间允许有空格、制表符等非换行空白。续行可以接合一个标识符、运算符或宏定义，文件位置及 `__LINE__` 仍计入跨过的物理行。原始字符串保留其中的反斜杠和换行。

像 `@tag` 这样的标注可以放在条件跳过的分支、被忽略的实参或字符串化的实参里。例如下面的宏产生 `"scout@north"`。

~~~cpp
#define CAPTION(x) #x
constexpr auto label = CAPTION(scout@north);
~~~

如果 `@` 最终出现在脚本表达式里，预处理器仍会报告源字符错误。`#` 保留实参中独立的反斜杠，只对字符和字符串字面量里的引号及反斜杠额外转义。用例见 compiler/tests/corpus/preprocessor/meta_tokens.cpp。

## 运算符的替代拼写

`<:`、`:>`、`<%`、`%>`、`%:`、`%:%:` 分别表示 `[`、`]`、`{`、`}`、`#`、`##`。例如 `%:define JOIN(a, b) a %:%: b` 可以直接定义一个粘贴宏。字符串化和粘贴都保留记号原拼写，只有最终传给解析器和 `advcc -E` 的独立符号才会统一为主拼写。

`Cell<::Slot>` 中的全局限定名仍以 `::` 开始。只有当 `<::` 后面紧跟 `:` 或 `>` 时，开头的 `<:` 才表示左方括号。`and`、`not`、`bitand` 等运算符不能用作宏名或形参名。用例见 compiler/tests/corpus/preprocessor/alternative_tokens.cpp。

## 展开规则

- 函数式宏的定义中，名字必须紧邻左括号。调用时两者可以有空白，也可以跨行。实参按照括号层次拆分，花括号和模板尖括号不能保护逗号。
- 普通形参取得预先展开的实参。`#` 对原始实参字符串化，`##` 在粘贴处使用原始记号。需要先展开再字符串化时，可让外层宏把实参传给包含 `#` 的内层宏。
- 展开后的记号和后续输入一起重新扫描，宏生成的函数式宏名也能与后面的括号组成调用。递归替换时，已经被抑制的宏名不会在同一条展开链上重新生效。
- 字符串化会去掉首尾空白，把内部的连续空白和注释归并成一个空格。宏定义体开头的空白不会出现在每次替换中。内部实参展开为空时，会继续传递原有的分隔空白。重新定义宏时，替换记号及记号之间有无空白都必须一致。
- `__VA_OPT__(...)` 用展开后的变参判断是否保留内容，不能在其中嵌套另一个 `__VA_OPT__`。空形参的占位会保留到外围粘贴完成。例如 `#define DECL(x, ...) __VA_OPT__(int x) ## count` 中，`DECL(, yes)` 产生 `int count`，`DECL(old_, yes)` 产生 `int old_count`。

## 条件和头文件

支持 `#if`、`#ifdef`、`#ifndef`、`#elif`、`#elifdef`、`#elifndef`、`#else` 和 `#endif`。宏是否已定义和宏值是否为真分开判断。`#if` 使用 64 位有符号及无符号整数语义，未定义标识符按 0 处理。支持短路、条件运算符、字符常量和整数分隔符。分隔符只能放在数字之间。被短路的表达式仍需满足语法。

预定义项有 `__ADVCC__`、`__cpp_fold_expressions`（201603L）、`__cpp_range_based_for`（202211L）、`__FILE__`、`__LINE__` 和用于条件判断的 `__has_include`。`#line` 可以调整后续诊断和位置宏的文件名、行号。相对包含和 `#pragma once` 始终依据真实源文件身份。

直接写出的尖括号头名按一个完整记号读取，保留路径里的连续空格和标点，也不会把路径的一部分当作宏名。通过宏生成的头名会先展开，再组合成路径。宿主接口位于 compiler/include/advcc/source.hpp。传入的 Include 回调同时处理 `#include` 和 `__has_include`，后者只判断回调有没有返回源，不执行头文件。

例如定义 `#define FILE_KEY array` 之后，直接写 `__has_include(<FILE_KEY>)` 查询名为 FILE_KEY 的头。如果在宏定义中写 `#define PROBE __has_include(<FILE_KEY>)` 再使用 `#if PROBE`，路径中的宏会展开，查询的是 array。探测表达式作为函数式宏的实参时同样会先做实参展开。用例见 compiler/tests/corpus/preprocessor/header_query.cpp。

SourceLimits 分别限制源码与宏展开的字节数、记号数以及包含和展开深度。中间记号和空形参占位也计入展开工作。验证用例见 compiler/tests/source_test.cpp、compiler/tests/corpus/preprocessor 和 compiler/tests/corpus/modern/pp_placemarkers.cpp。
