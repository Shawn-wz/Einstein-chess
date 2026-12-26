# 价值网络第一轮实验

后续见[第二轮八视角蒸馏与限时对局](value-net-round2.md)。

在 [双线方案](ai-parallel-plan.md) 的 A 线上保留现有搜索代码。复用 v1 五层软标签，先按对局隔离，再排除与验证集的八种等价表示重合的 5 条训练局面，剩下 17,995 条训练和 2,000 条验证。六组从随机初始化开始，统一使用种子 67901、洗牌种子 67902、Adam、学习率 0.0005、批大小 256 和 80 轮训练。增强组每次使用一个局面时独立抽取三种对称操作的组合，推理只用原始方向。

## 固定深度

在 365 个已知全部候选精确值的局面上调用原 C++ FullScores，平均决策损失按每手等权，以胜率百分点计。五层耗时包含迭代加深与缓存初始化。V5 和两个旧模型仅作为历史锚点。

| 权重 | 验证 MSE | 一层损失 | 三层损失 | 五层损失 | 五层平均 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| V5 | — | 3.867 | 2.102 | 0.581 | 1.41 |
| n32pl | — | 3.107 | 1.362 | 0.407 | 1.42 |
| w128p | — | 2.875 | 1.481 | 0.421 | 6.60 |
| 32×16 | 0.021907 | 4.242 | 1.901 | 0.600 | 1.55 |
| 32×16 增强 | 0.023060 | 4.090 | 2.248 | 0.549 | 1.56 |
| 128×64 | 0.014696 | 3.373 | 1.489 | 0.572 | 6.75 |
| 128×64 增强 | 0.012585 | 2.461 | 1.312 | 0.367 | 6.67 |
| 256×128 | 0.014732 | 3.585 | 1.500 | 0.408 | 22.51 |
| 256×128 增强 | **0.010888** | **1.982** | **0.971** | **0.325** | 22.75 |

## 同预算决策

同一批残局改用 50 ms MoveOnly。机器负载会改变完成深度。

| 权重 | 完成深度中位数 | 平均损失（百分点） | 次优手数 | 损失超过 5 个百分点 |
| --- | ---: | ---: | ---: | ---: |
| V5 | 14 | 0.01869 | 4 | 1 |
| n32pl | 13 | 0.02047 | 4 | 1 |
| 128×64 增强 | 8 | 0.24344 | 13 | 6 |
| 256×128 增强 | 6 | 0.27180 | 24 | 7 |

大网在相同层数下对这批残局更准，直接接入限时搜索时牺牲的深度抵消了收益。保留 256×128 增强版为离线教师候选。下一轮需扩大数据、重复训练种子、验证蒸馏，并用独立换色对局衡量棋力。当前样本偏向容易求解的残局。

## 复现

在本 worktree 根目录执行。训练使用安装 PyTorch 的 Python，评测脚本只需要标准库。旧数据来自主工作区的本地 build 目录。新权重和日志保存在本 worktree 的 build/widths-67901。

```powershell
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
& $py -B tests/value_symmetry_test.py
./training/compare-widths.ps1 -Python $py -Data ../../build/value-distill-67701
g++ -std=c++17 -O2 -Wall -Wextra -static -I. tests/value_benchmark.cpp game.cpp ai.cpp network.cpp value.cpp value-search.cpp -o build/value-benchmark.exe
$proof = '../../build/botzone-phase1/analysis-v1/proof'
$old = @('models/value-distilled-v5.txt','../../build/value-capacity-67802/n32pl.txt','../../build/value-capacity-67802/w128p.txt')
$weights = $old + (Get-ChildItem build/widths-67901/*.txt).FullName
python -B tests/value_benchmark.py $proof @weights
python -B tests/value_benchmark.py $proof $old[0] $old[1] build/widths-67901/128-sym.txt build/widths-67901/256-sym.txt --depths --ms 50
```
