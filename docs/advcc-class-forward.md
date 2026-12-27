# advcc 类模板的前置声明与实例化

可以先声明类模板，让两个模板通过指针或引用互相引用。指针指向的对象需要在访问其成员之前完成定义。

```cpp
template<class T> struct Unit;
template<class T> struct Effect;
using Actor = Unit<int>;

template<class Value> struct Unit {
    Value hp;
    Effect<Value>* active;
};
template<class Value> struct Effect {
    Unit<Value>* target;
    Value amount;
};

int main() {
    Actor hero{12, nullptr};
    Effect<int> boost{&hero, 5};
    hero.active = &boost;
    return hero.hp + hero.active->amount;
}
```

## 定义何时生效

- 指针、引用、类型别名和普通函数声明可以提到不完整的特化。仅作为另一个模板的类型实参时，也可以保留不完整类型。
- 定义对象、按值嵌入字段、继承、构造、申请存储、查询对象大小或查找成员需要相应的类定义。按值递归形成的环没有有限布局，编译器会报错。
- 重声明要求模板参数数量、种类和参数包一致。参数可以改名，先后两次声明中的默认值可以合并。一个位置重复提供默认值会报错。
- 主模板和常用偏特化都可先声明后定义。一个显式特化也能独立地先声明，即使主模板已经有定义，该特化仍然是不完整类型，直到提供自己的定义。
- 显式特化的定义是具体的类，编译器会检查其类体。首次需要从主模板或偏特化实例化类定义之后，再引入匹配的特化会报错。仅有指针或别名时仍可以特化。

```cpp
template<class T> struct Bonus { T value; };
using Special = Bonus<int>;
Special* current;

template<> struct Bonus<int>;
template<> struct Bonus<int> { int base, extra; };

int main() {
    Special special{4, 7};
    current = &special;
    return current->base + current->extra;
}
```

## 实现和边界

前端按主模板与规范化后的实参缓存类型身份。需要类定义时才选择显式特化、偏特化或主模板。后续声明沿用原来的身份，既有指针、别名和重载签名都不需要重写。查询模板名称和实参供推导使用时，不会仅为查询而展开模板体。延后的类定义仍受模板深度和实例数量限制。

目前只处理单个翻译单元。尚不支持显式实例化声明 `extern template`、嵌套类模板的类外显式特化或完整的两阶段名字查找。偏特化重声明按参数改名后的语法形状比较，复杂等价表达式和跨作用域默认实参的名字绑定仍有限制。直接声明、类型查询和已知变量的成员访问可在解析时检查，依赖重载、推导或模板体的表达式有些要等到求值或生成代码时才能确定类型。避免依赖晚到的定义改变先前表达式的含义。

正例见 compiler/tests/corpus/class_forward/，拒绝用例见 compiler/tests/diagnostics_test.cpp。
