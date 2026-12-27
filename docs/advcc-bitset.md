# 固定容量位集合

用 `#include <bitset>` 引入 `std::bitset<N>`。容量在编译期指定，位置 0 对应整数最低位。适合用一组位置表示可以选取的目标、已触发的事件或相邻格。

```cpp
std::bitset<130> marked;
marked.set(63).set(128);
auto candidates = marked | (marked << 1) | (marked >> 1);
candidates.reset(64);
bool eligible = candidates[127];
```

## 接口与开销

默认构造全零。用 `unsigned long long` 构造时保留最低的 `min(N, 64)` 位，其他位置补零。每个对象占 `W = max(1, ceil(N / 64))` 个 VM 单元，不分配堆内存。尾部不足 64 位的部分始终清零。整组移位超过或等于容量时结果全零。

| 用途 | 接口 | 最坏时间 |
| --- | --- | --- |
| 读写单个位置 | `test(i)`、`[i]`、`set(i, value = true)`、`reset(i)`、`flip(i)` | O(1) |
| 设置整组 | `set()`、`reset()`、`flip()` | O(W) |
| 容量 | `size()` | O(1) |
| 查询 | `count()`、`all()`、`any()`、`none()` | O(W) |
| 同容量集合的逻辑与比较 | `&`、`\|`、`^`、`~`、`==`、`!=`，二元逻辑运算支持复合赋值 | O(W) |
| 移位和整数转换 | `<<`、`>>`、`<<=`、`>>=`、`to_ullong()` | O(W) |

非 const 对象的下标返回 `bitset<N>::reference`。例如 `auto r = flags[2]` 让 `r` 继续指向原位置，`r.flip()` 会修改原对象。代理间赋值复制当前位值，`~r` 返回取反后的布尔值。原对象销毁后不得使用代理。用 `bool saved = flags[2]` 或 `auto saved = flags.test(2)` 保存快照。const 下标直接返回 `bool`。

## 边界与限制

- `bitset<0>` 保留一个全零单元，`none()` 和 `all()` 均为真，`any()` 为假，计数和整数转换都返回零。
- 所有单位置操作都在访问前检查下标，包括 `operator[]`。下标越界会触发 VM 故障码 5。空集合没有合法下标。
- `to_ullong()` 允许容量超过 64。只要第 64 位及更高位全部为零就可以转换，否则触发故障码 6。
- 以 C++17 的运行时用法为目标。编译期计算中对临时下标代理赋值受限，可改用 `set(i, value)`。未提供 `to_ulong()`、字符串、流和哈希接口。

## 复测

compiler/tests/corpus/bitset/strategy.cpp 计算标记位置及相邻位置中可用的位置数。下面的数字来自 85caa77 加入本头文件后的本地测试，均为运行一次的 VM 计费，包含入口和辅助函数。两种容量的返回值均为 8，初始化计费均为零。优化器或示例变化会影响结果。

| 入口 | 容量 | -O0 | -O1 | -O2 |
| --- | ---: | ---: | ---: | ---: |
| small | 16 | 280 | 171 | 92 |
| large | 130 | 803 | 461 | 369 |

```sh
advcc -O2 --entry small --arg 42 --stats --run compiler/tests/corpus/bitset/strategy.cpp
advcc -O2 --entry large --arg 42 --stats --run compiler/tests/corpus/bitset/strategy.cpp
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite bitset --check-headers --ubsan --cxx g++ --cxx clang++
```
