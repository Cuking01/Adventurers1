# 组队决策样本

`three` 依次使用王者铜、冰棍、阳光加冰，适用于模拟器 `--mixed` 默认红方。三个策略交给 SDK 的 Team.select，冰棍的顺序优先级更高。只有仲裁胜者提交行动。

`five` 再放入王者铜和冰棍，作为允许重复的压力测试。自定义仲裁器先比紧急程度，再比评分。完全相同时从上次成功出手的下一位向后轮转。无行动时保留游标。两队都允许减员，阵亡位置仍占据格子。

## 编译和试跑

从仓库根目录执行。五人版本将命令中的 three 换成 five，需按上述顺序配置五位己方英雄。

```sh
p=benchmarks/strategies
build/linux/compiler/advcc -O2 -Isdk "$p/three.cpp" "$p/targets.cpp" "$p/copper.cpp" "$p/ice.cpp" "$p/sunshine.cpp" -o build/three-cpp.advm
build/linux/compiler/advtsc -O2 "$p/three.ts" -lgc16 -o build/three-ts.advm
build/linux/simulator --mixed --first red --seed 1 --red-script build/three-cpp.advm
build/linux/simulator --mixed --first red --seed 1 --red-script build/three-ts.advm
```

用 `-O0` 编译 TS 样本做语义对照时建议加 `--stack-words 1024`。基线 6b73471 的三人策略在默认 512 格栈上第一次决策就会触发栈故障，两种 GC 库均可复现。比较优化前后时应保持相同栈配置，另测默认配置下的资源边界。

## 对照要点

- 每次决策先记录所有敌方槽位的存活情况和生命值。范围技能寻找连续三格内存活最多的一组，同人数时优先总生命值低的一组，再按阵位靠前优先。单体技能通过 canTarget 判断嘲讽、潜行和猎物等对选择的影响。
- 王者铜和冰棍会先提出保底行动，再尝试用更高优先级的技能刷新同一个提议槽。冰棍为已就绪的大招和多目标冰雨术预留行动力，阳光加冰在潜行时等待潜能积累。
- 两套脚本都在所有存活的己方英雄完成提议后提交胜者。等待也返回零级排名，确保两套 SDK 都查询 hasProposal。判断行动仍以宿主槽位为准。比较 SYS 编号次序和有意义的参数时，应允许 SDK 复用的缓冲区有不同的尾部填充。
- TS 每八次决策在读取当前战局前主动回收一次。报告决策费用时保留这些峰值，另列 GC 开销。C++ 和 TS 均不依赖玩家随机数流。
