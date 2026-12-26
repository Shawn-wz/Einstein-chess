# A 线第三轮　128×64 新标签学生

在第二轮冻结的同一批 20 万条八视角教师软标签上，按 64×32 学生的同一配方训练 128×64 学生，并在 50 ms 与 990 ms 下测试。50 ms 直接对局与当前 64×32 基线打平（1,000 对 50.50%，区间 49.00%–52.00%）；990 ms 的 100 对筛选中对 V5 为 57.00%（区间 52.00%–62.00%），点估计高于 64×32 与先前测试的大网。后续在独立种子 83000–83999 的 1,000 对确认中，128×64 新学生对 V5（均 990 ms）为 52.35%（95% 区间 50.65%–54.05%，p=0.0083），通过预设门槛；详情见 [long-limit-990.md](long-limit-990.md)。当前 50 ms 默认基线保持 64×32，990 ms 版本是否启用待定。

## 训练设置

- 训练数据：`../value-net/build/a2/ensemble.train.jsonl`，200,000 条掷骰前局面（10,999 局本地 V5 自对弈；轨迹 100k、其他合法后继 60k、分歧候选 40k），标签为 256×128 增强网八视角预测的算术平均；整局隔离测试 0–499 局、验证 500–999 局。验证集与选模使用 `holdout/depth5.validation.jsonl`（1,000 条自然轨迹样本，v1 五层标签）。
- 配方与第二轮 64×32 学生一致：`train-value.py --soft-labels --symmetry --hidden 128 64 --seed <68011|68012|68013> --data-seed 68003 --learning-rate 0.0005 --epochs 40 --steps-per-epoch 500`，批大小默认 256、随机对称增强、Adam、每 500 步在验证集选模；共 13,057 个参数。
- 按验证 MSE 选出种子 68011 的权重保存为 `models/value-student-a2-128.{pt,txt}`（文本权重 SHA-256 `abf529719a5a243c4da102e3782f6b101a7b33260766bb4b2a563da0177322b1`）。

## 拟合与决策指标

三个种子最佳验证 MSE（v1 五层验证目标）：

| 模型 | 参数量 | 验证 MSE（3 种子均值 [范围]） | 测试自然 MSE（种子 68011） | 测试精确 MSE | 测试一步损失（百分点） |
| --- | ---: | --- | ---: | ---: | ---: |
| V5 32×16 | 1,729 | 0.0236896 | 0.0212437 | 0.0756991 | 4.3718 |
| 64×32 学生 | 4,481 | 0.0135690 [0.0135592–0.0135808] | 0.0129492 | 0.0434240 | 2.5540 |
| **128×64 学生** | **13,057** | **0.0127472 [0.0125380–0.0129635]** | **0.0116351** | **0.0378769** | **2.7228** |
| 256×128 教师（八视角均值） | 42,497 | 0.0123198 | 0.0110426 | 0.0356667 | 2.1944 |

- 128×64 学生验证 MSE 比 64×32 均值低约 6.1%，自然/精确 MSE 都更接近八视角教师；验证集上种子 68011 损失 2.3668，已接近教师均值 2.3471。
- 测试集单种子一步损失存在波动：128×64 三个种子分别为 2.7228、2.5873、2.4581 个百分点（64×32 为 2.5540）；MSE 改善没有稳定转化为一步 argmin 损失。

同一批 923 手全候选精确小距离残局上的固定深度与 50 ms 评测（单位：百分点）：

| 模型 | 一层损失 | 三层损失 | 五层损失 | 50 ms 平均损失 | 50 ms 次优 / 大错 | 50 ms 深度中位数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| V5 | 4.372 | 2.641 | 1.086 | 0.00022 | 1 / 0 | 17 |
| 64×32（68011） | 2.554 | 1.532 | 0.418 | 0.01477 | 7 / 1 | 15 |
| 128×64（68011） | 2.723 | 1.177 | 0.441 | 0.01645 | 7 / 0 | 11 |
| 128×64（68013） | 2.458 | 1.094 | 0.491 | 0.02108 | 11 / 1 | 11 |
| 256×128 增强单视角 | 2.635 | 1.310 | 0.568 | 0.15284 | 42 / 8 | 7 |

这批小距离残局在 50 ms 下 64×32 已经只有 7 手次优；128×64 推理更慢，50 ms 深度从 15 降到 11，损失反而略高（第三层 128×64 更好，第五层接近，符合容量—深度取舍）。

## 50 ms 对局：128×64 学生对 64×32 基线

随机布阵、换色配对、原 MoveOnly 50 ms，双方均正常完成、无后备选步：

| 阶段 | 种子 | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 执红 / 执蓝胜 | 胜率（配对 95% 区间） | \(p\) |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 筛选 200 对 | 75000–75199 | 21 / 147 / 32 | 211 / 400 | 123 / 88 | 52.75%（49.25%–56.25%） | 0.1690 |
| **主比较 1,000 对** | 75200–76199 | 114 / 762 / 124 | 1,010 / 2,000 | 558 / 452 | **50.50%（49.00%–52.00%）** | 0.5597 |

主比较中 128×64 完成深度中位数 4（1–6 / 7–12 / 13+ 为 4 / 4 / 6），64×32 为 5（4 / 5 / 7）；双方 P95 为 50.132 / 50.130 ms，最大 51.638 / 52.414 ms，后备 0。**128×64 在 50 ms 下没有测出超过 64×32 的收益，暂不替换基线。**

## 990 ms 筛选：128×64 新学生对 V5

使用与 [long-limit-990.md](long-limit-990.md) 相同的 100 对种子 74000–74099（随机布阵），128×64 新学生对 V5 990 ms：

| 候选（990 ms 对 V5） | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 胜率（95% 区间） | \(p\) |
| --- | --- | ---: | ---: | ---: |
| 64×32 当前基线 | 16 / 65 / 19 | 103 / 200 | 51.50%（45.50%–57.50%） | 0.7359 |
| 128×64 旧标签增强网 | 12 / 64 / 24 | 112 / 200 | 56.00%（50.00%–61.50%） | 0.0652 |
| 256×128 旧标签增强网 | 12 / 64 / 24 | 112 / 200 | 56.00%（50.00%–62.00%） | 0.0652 |
| **128×64 新标签学生** | **7 / 72 / 21** | **114 / 200** | **57.00%（52.00%–62.00%）** | **0.0125** |

同 100 对种子的配对差（百分点）：128 新学生相对 64×32 为 +5.50（区间 −0.50 至 +11.50），相对旧 128 为 +1.00（−4.00 至 +6.00），相对 256 为 +1.00（−5.50 至 +7.50）；差异都不显著。

本场 128×64 新学生完成深度中位数 6（5 / 6 / 9），V5 为 7（6 / 7 / 11）；双方后备 0，P95 990.143 / 990.144 ms，最大 990.572 / 990.407 ms。990 ms 下深度差缩小到约一层，128×64 的价值精度优势开始体现，但 100 对筛选的区间仍宽。

## 分析

- **50 ms 下容量仍换不回深度损失。** 128×64 新学生的验证/测试 MSE 都显著低于 64×32，但 50 ms 主比较 1,000 对仅 50.50%（区间 49.00%–52.00%，\(p=0.560\)），完成深度中位数从 5 降到 4。这与前几轮“MSE 改进不自动转化为 50 ms 棋力”的结论一致，当前 50 ms 默认基线继续使用 64×32。
- **990 ms 下 128×64 新学生是目前筛选中最好的。** 深度代价只剩约一层（6 对 7），价值精度提高转化为 57.00% 对 V5 的胜率，且点估计高于旧标签 128×64（+1.0 个百分点）。不过 990 ms 全部结果都基于同一批 100 对种子，相对 64×32 的 +5.5 个百分点区间含零；种子 68011 之外的 128 种子也未进入对局。
- **下一步若沿 128×64 方向继续**：先在独立种子用 1,000 对确认 128×64 新学生（990 ms）对 64×32 或 V5 的胜率，并纳入 Botzone 强强布阵分布；若通过，再考虑作为 990 ms 档位的候选配置。50 ms 档位不改。后续已完成对 V5 的独立 1,000 对确认（52.35%，95% 区间 50.65%–54.05%）和 200 对 128×64 990 ms 对 64×32 50 ms 小规模直接对打（54.00%，95% 区间 50.25%–57.75%，初步正向），详见 [long-limit-990.md](long-limit-990.md)。

## 局限

- 验证/测试集是第二轮同一批 12,000 局自对弈分布与 923 手小距离精确残局；这些诊断指标与整局 50 ms 棋力持续脱钩。
- 50 ms 主比较为 1,000 对随机布阵、对 64×32 基线，区间约 ±1.5 个百分点；990 ms 为 100 对随机布阵、对 V5，区间约 ±5 个百分点，未做多重比较校正，也未使用 Botzone 布阵。
- 只有验证 MSE 最低的种子 68011 进入对局；128×64 三个种子测试一步损失在 2.46–2.72 之间波动。
- 990 ms 下 128×64 新学生的最大选步 990.572 ms，未见 1009 ms 异常；但 1000 ms 平台的部署余量仍需另行验证。

## 产物与复现

产物在 `build/merge/student128/`：`students/ensemble-128-{68011,68012,68013}.{pt,txt,log}`、`review-validation.csv`、`review-test.csv`、`benchmark-test.csv`、`screen50/`、`main50/`、`smoke/`；990 ms 结果在 `build/merge/long990/net128-student/` 与 `compare-with-128new.json`。候选权重复制到 `models/value-student-a2-128.{pt,txt}`。

```powershell
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
foreach ($seed in 68011,68012,68013) {
    & $py -B -u training/train-value.py ../value-net/build/a2/ensemble.train.jsonl ../value-net/build/a2/holdout/depth5.validation.jsonl "build/merge/student128/students/ensemble-128-$seed" --soft-labels --symmetry --hidden 128 64 --seed $seed --data-seed 68003 --learning-rate 0.0005 --epochs 40 --steps-per-epoch 500
}
& $py -B tests/review_students.py ../value-net/build/a2 test ../value-net/build/widths-67901/256-sym.pt models/value-distilled-v5.pt ../value-net/build/a2/students/ensemble-64-68011.pt build/merge/student128/students/ensemble-128-68011.pt
g++ -std=c++17 -O2 -Wall -Wextra -static -I. tests/value_benchmark.cpp game.cpp ai.cpp network.cpp value.cpp value-search.cpp -o build/merge/value-benchmark.exe
& $py -B tests/value_benchmark.py ../value-net/build/a2/test models/value-distilled-v5.txt ../value-net/build/a2/students/ensemble-64-68011.txt build/merge/student128/students/ensemble-128-68011.txt --exe build/merge/value-benchmark.exe --depths 1 3 5 --ms 50
& $py -B tests/run_merge_match.py "value-time50=build/merge/student128/students/ensemble-128-68011.txt" "value-time50=models/value-student-a2-64.txt" 75000 200 build/merge/student128/screen50 --workers 8
& $py -B tests/run_merge_match.py "value-time50=build/merge/student128/students/ensemble-128-68011.txt" "value-time50=models/value-student-a2-64.txt" 75200 1000 build/merge/student128/main50 --workers 8
& $py -B tests/review_merge_match.py build/merge/student128/main50
& $py -B tests/run_merge_match.py "value-time990=build/merge/student128/students/ensemble-128-68011.txt" "value-time990=models/value-distilled-v5.txt" 74000 100 build/merge/long990/net128-student --shard-size 10 --workers 10
& $py -B tests/review_merge_match.py build/merge/long990/net128-student --limit-ms 990
```

（`run_merge_match.py` 输出目录需为新建空目录；`merge-match.exe` 编译命令见 [merge-round1.md](merge-round1.md)。）
