# 脚本类型标识

脚本包含 typeinfo 后可使用 `typeid(T)` 和 `typeid(expr)`。这两个表达式返回静态存储期的 `const std::type_info&`，能取地址和比较，不能复制描述符。需要按值传递或作为容器键时使用 typeindex 中的 `std::type_index`。

## 表达式和类型

- 最外层的引用与 const 不影响身份，`typeid(const int&)` 等于 `typeid(int)`。指针所指类型的 const、数组长度、函数签名和模板实参仍参与比较。整数别名按脚本实际类型处理，例如 long 与 int 是同一种类型。
- `typeid(expr)` 保留数组和函数类型。只有多态类的左值和将亡值会求值一次，并读取当前动态类型。其余情形只检查表达式类型。例如 `typeid(++n)` 不改变 n。查询多态类纯右值同样不运行产生这一临时对象的函数。
- 类本身需要有完整定义。指向前置声明类型的指针可以直接查询。未包含 typeinfo、复制描述符或查询不完整类会产生编译诊断。
- 多态基类引用在运行时返回最派生类的类型。构造和析构期间随当前虚表切换。对空多态指针求 `typeid(*p)` 触发 TRAP 13。对非多态指针求同一表达式不会解引用。
- 常量求值可比较静态类型标识，并在常量表中保存描述符地址。需要查询动态类型的表达式不参与常量求值。

## 接口和边界

`std::type_info` 提供 ==、!=、before 和 hash_code。before 和 hash_code 使用链接后的描述符地址，顺序和散列码限于当前映像。跨版本和跨程序持久化需要应用自己定义稳定编号。`std::type_index` 还提供关系比较及 `std::hash<std::type_index>`。

没有类型名字字符串、bad_typeid 异常或 dynamic_cast。查询精确类型不能替代带有继承路径、访问权限和地址调整的通用运行时转换。需要访问基类时仍可使用普通指针及引用转换。

## 存储和链接

每种被运行时代码使用的静态类型占一个全局单元。仅在常量求值中比较且未导出地址的非多态类型不占运行时空间。每个已生成虚表的多态类都会保留一个描述符，每张虚表在原槽零之前多一个记录描述符地址的全局单元。对象中的表指针仍指向槽零，虚调用和 this 调整沿用原来的槽位置。对象大小不变，普通虚调用不用读类型标识。

各翻译单元按限定类型名和模板实参生成可合并符号，包括仅有前置声明的指针所指类型。匿名命名空间的类型、局部类和闭包在当前实现中保留翻译单元内身份。旧对象缺少虚表前缀，须用当前版本的工具重编全部 .o 与 .a。虚表前缀始于 ADVO 0.0.6，当前格式见 docs/advcc-link.md。ADVA 包装格式版本不变。

实现位置为 compiler/src/cpp/types.cpp、compiler/src/cpp/inheritance.cpp、compiler/src/cpp/object_file.cpp、compiler/src/cpp/eval.cpp 和 compiler/src/cpp/constexpr.cpp。回归用例位于 compiler/tests/corpus/rtti、compiler/tests/corpus/cpp23/type_constexpr.cpp 和 compiler/tests/archive.py。
