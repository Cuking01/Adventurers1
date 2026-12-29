# advcc 内存和零结尾字符串操作

`<cstring>` 提供 std 命名空间下的函数，也有全局名字。`<string.h>` 同时提供全局 size_t。两个头文件共用同一份实现，均可独立使用，无须链接分配库。

| 接口 | 行为 |
|---|---|
| memcpy、memmove | 复制指定数量的寻址单元，只有 memmove 允许源和目的区间重叠 |
| memset | 每个单元写入传入值转换成无符号单元后的位模式 |
| memcmp、memchr | 按无符号单元比较或查找，遇零继续 |
| strlen、strcmp、strncmp | 在首个零处停止，strncmp 另受给定长度限制 |
| strcpy、strncpy | strcpy 复制含结尾零的序列。strncpy 最多读取给定长度，源较短时补零到指定长度，截断时不额外写零 |
| strcat、strncat | 在原末尾追加。strncat 的上限只计算从源中追加的字符，另写一个结尾零 |
| strchr、strrchr、strstr、strpbrk | 查找首次或末次出现的字符、首个子串或字符集合中的任意成员。没找到时返回空指针 |
| strspn、strcspn | 统计开头连续属于或不属于字符集合的长度 |

每个 VM 单元有 64 位，`sizeof(int)` 与 `sizeof(char)` 都是 1。memset 填入 255 时，每个单元都得到数值 255。将所有位都置为一应传入 -1。移植原生代码时，复制普通数组可沿用 sizeof 表达式。按字节拼装文件格式的代码不能假定这里每步前进 8 位。memcmp 和 strcmp 一类的比较只约定结果符号。

普通字符串按 Unicode 标量存储。strlen 对 `"冰棍"` 返回 2，首个内嵌零之后的数据要改用明确长度的内存接口。标准字符串容器和视图见 docs/advcc-string.md。

调用者负责检查缓冲区范围、对象生命周期和重叠规则。内存操作不会调用构造和析构。只有适合按位复制的对象才可依赖复制后的值。未提供依赖区域设置、错误字符串或全局分词状态的接口。

跨编译器对照用例在 compiler/tests/corpus/algorithms/bytes_move.cpp、compiler/tests/corpus/algorithms/bytes_fill.cpp、compiler/tests/corpus/algorithms/cstring.cpp 和 compiler/tests/corpus/algorithms/cstring_search.cpp。原生分支按宿主单元宽度核对，脚本分支另测整格写入、无符号比较和 Unicode。
