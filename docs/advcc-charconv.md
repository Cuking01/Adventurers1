# 整数与文本转换

脚本的 `<charconv>` 在调用者提供的区间内解析和输出整数，既不申请堆空间，也不要求输入以零结尾。可以将 `std::string_view` 的片段直接传入，输出也可按实际长度构建视图。

```cpp
#include <charconv>
#include <string_view>

int main() {
    std::string_view field = "cost=125";
    auto cut = field.find('=');
    if (cut == std::string_view::npos) return -1;
    auto token = field.substr(cut + 1);
    int cost = 0;
    auto parsed = std::from_chars(token.begin(), token.end(), cost);
    if (parsed.ec != std::errc{} || parsed.ptr != token.end()) return -2;

    char output[20];
    auto written = std::to_chars(output, output + 20, cost, 16);
    if (written.ec != std::errc{}) return -3;
    std::string_view hex(output, written.ptr - output);
    return hex == "7d";
}
```

## 返回值与错误

两个函数都返回包含 `ptr` 和 `ec` 的对象，支持结构化绑定。`std::errc{}` 表示成功。`<system_error>` 只提供这里用到的错误名称，跨平台时应比较名称，不能依赖其底层整数编码。

| 情况 | ec | ptr |
|---|---|---|
| 解析成功 | std::errc{} | 第一个未匹配字符，或 last |
| 没有匹配到数字，包括只有负号 | invalid_argument | first |
| 数值超出目标整数范围 | result_out_of_range | 跳过全部匹配位后的第一个字符，或 last |
| 输出成功 | std::errc{} | 写出的最后一个字符之后 |
| 输出区间太短 | value_too_large | last |

解析失败时目标变量保持不变。只解析了前缀也可能成功，比如十进制的 `"12mp"` 读到 12 后停在 m。要求整个字段都是整数时，还要检查 `ptr == last`。如果遇到多余字符时也要保留原值，可以先写入临时变量，通过两项检查后再赋值。

输出不追加零字符，区间恰好容纳全部数字和负号即可。输出失败时区间内的内容未指定。调用者应先检查 `ec`，再按 `ptr` 切出有效片段。十进制下 20 个字符足以容纳任意脚本整数，二进制下最小有符号值连负号共需 65 个字符。

## 支持范围

- 脚本的 `int` 和 `unsigned` 都是 64 位。与原生编译器对照极值时，请用 `<cstdint>` 的 `std::int64_t` 和 `std::uint64_t`。这里不支持 bool、字符类型或浮点数转换。
- 默认十进制，合法基数为 2 到 36。只能识别 ASCII 数字和英文字母，解析不区分大小写，输出使用小写字母。不会跳过空白、加号、`0x` 或 `0b`。负号只适用于有符号整数。原生库要求基数合法，脚本库对范围外的基数返回 `invalid_argument`。
- 解析在乘加之前判断是否超出范围，能表示最小有符号整数。输出先写低位再原地反转，不需要额外的字符数组。时间与处理的字符数成正比，额外空间为 O(1)。
- 整数接口可参与脚本的常量求值。比较原生结果时，运行期接口采用 C++17，常量求值采用 C++23。

## 验证

compiler/tests/corpus/charconv 覆盖全部合法基数、极值、溢出后的指针位置、缓冲区边界和文本字段解析。compiler/tests/corpus/cpp23 另有常量求值与结果比较。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite charconv --suite string_view --suite cpp23 --cxx g++ --cxx clang++ --check-headers --ubsan --jobs 3
```
