# 990 ms 限时与多个价值网络筛选

按本轮要求，把自定义搜索时限上限从 500 ms 改为 **990 ms**（`gui_main.cpp` 自定义滑块/按钮边界、`save.cpp` 存档校验、`documents/development-notes.md` 操作说明；默认大师/ Botzone 仍为 50 ms）。同时把 `merge-match` 的策略参数扩展为通用的 `value-time<毫秒>=<权重路径>`，在 990 ms 下对四个价值网络做 100 对换色筛选。

## 实验设置

- 候选网络（A 侧，均为原 MoveOnly 搜索 990 ms，随机布阵）：
  - `net64`：`models/value-student-a2-64.txt`，64×32 当前默认基线；
  - `net128`：128×64 增强网（`.worktrees/value-net/build/widths-67901/128-sym.txt`，复制到 `build/merge/long990/`）；
  - `net256`：256×128 增强网（同目录 `256-sym.txt`）。
- 参照对手（B 侧）：`models/value-distilled-v5.txt`（32×16，原 V5），同样 `value-time990`。
- 三个候选共用随机布阵与骰序种子 74000–74099（100 对，每组 200 局），换色配对；每匹配 10 个 shard、每个 10 对、10 个进程并发。以整对为单元做 40,000 次重采样（种子 20261226）计算 95% 区间，\(p\) 为双胜/双负对数的精确符号检验。
- 注意：`128-sym` 与 `256-sym` 是 A 线第一轮用旧 v1 五层标签训练的增强网，不是用 20 万条八视角标签蒸馏的学生；本轮只是检验“时限放宽后大网是否重新有竞争力”，不是同数据配方下的宽度对照。

## 结果

| 候选（990 ms 对 V5 990 ms） | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 胜率（配对 95% 区间） | \(p\) |
| --- | --- | ---: | ---: | ---: |
| `net64` 64×32 | 16 / 65 / 19 | 103 / 200 | 51.50%（45.50%–57.50%） | 0.7359 |
| `net128` 128×64 增强 | 12 / 64 / 24 | 112 / 200 | 56.00%（50.00%–61.50%） | 0.0652 |
| `net256` 256×128 增强 | 12 / 64 / 24 | 112 / 200 | 56.00%（50.00%–62.00%） | 0.0652 |

同一批 100 对种子的候选间配对差（百分点）：

| 对比 | 差值 | 配对 95% 区间 | 成对更高 / 更低对数 |
| --- | ---: | ---: | ---: |
| `net128 − net64` | +4.50 | [−1.00, +10.50] | 20 / 12 |
| `net256 − net64` | +4.50 | [−2.00, +11.00] | 21 / 15 |
| `net256 − net128` | 0.00 | [−6.00, +6.00] | 16 / 15 |

## 深度与耗时

完成深度中位数（整体 / 1–6 / 7–12 / 13+）；双方后备选步均为 0，P95、最大耗时单位为 ms：

| 匹配 | 一方 | 完成深度中位数 | 后备 | P95 | 最大 |
| --- | --- | --- | ---: | ---: | ---: |
| `net64` 对 V5 | `net64` | 6 / 5 / 7 / 11 | 0 | 990.137 | 990.378 |
| `net64` 对 V5 | V5 | 7 / 6 / 7 / 11 | 0 | 990.136 | 990.485 |
| `net128` 对 V5 | `net128` | 6 / 5 / 6 / 9 | 0 | 990.157 | 1009.632 |
| `net128` 对 V5 | V5 | 7 / 6 / 7 / 11 | 0 | 990.158 | 990.412 |
| `net256` 对 V5 | `net256` | 5 / 4 / 5 / 8 | 0 | 990.204 | 990.387 |
| `net256` 对 V5 | V5 | 7 / 6 / 7 / 11 | 0 | 990.199 | 990.368 |

`net128` 的 1009.632 ms 出现在种子 74050 第 12 手（8 子、深度 6）的单次选步，超出 990 ms 约 19.6 ms；其余记录最大不超过 990.485 ms。跨 10 进程并发运行，存在少量调度尾部风险。

## 分析

- **放宽到 990 ms 后，大网的点估计反超 64×32 学生。** `net128` 与 `net256` 对 V5 都是 56.00%（区间下端恰在 50%，\(p=0.065\)），相对 `net64` 的配对点估计提升 +4.5 个百分点；`net128` 与 `net256` 完全打平。但 100 对筛选的区间很宽（配对差区间均含零），不能据此判定显著。
- **与 50 ms 结论不矛盾：时限改变了精度/深度权衡。** 50 ms 下 128×64/256×128 在 365 手精密样本上把深度从 14 压到 8/6，决策损失升到 0.24/0.27 个百分点；990 ms 下四个网络都能多搜数层（V5 分阶段 6/7/11，`net128` 5/6/9，`net256` 4/5/8），大网相对 V5 的深度差缩小到 1–2 层，固定深度下价值精度优势开始能抵过搜索深度损失。`net256` 深度最低但胜率与 `net128` 相同（都 56%），符合“更准但更慢”的取舍。
- **`net64` 在 990 ms 下只有 51.5%，但样本不足以说明它比 50 ms 的 52.4%–54.25% 变差。** 这次是 100 对（约 ±6 个百分点区间），且种子集合不同；只说明在 990 ms 下大网不再像 50 ms 那样明显吃亏。
- **当前仍不能直接替换基线。** 128×64 / 256×128 用的是旧五层标签配方，且本次只是 100 对筛选。若沿这条线继续，建议先给 128×64 与 256×128 用同一批 20 万条八视角标签重训，再做独立 1,000 对确认（并加 Botzone 常见布阵条件），同时给 990 ms 设定更保守的安全余量（如 950 ms），避免 1000 ms 平台硬限下偶发超时。

## 产物与复现

本地目录 `build/merge/long990/`：`net64/`、`net128/`、`net256/{match-*.csv,shard-*.log,summary.json,review.txt}`、`compare.json`、`smoke/`；宽网权重副本 `128-sym.txt`、`256-sym.txt`（来自 `.worktrees/value-net/build/widths-67901/`）。

```powershell
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
$v5 = 'value-time990=models/value-distilled-v5.txt'
& $py -B tests/run_merge_match.py "value-time990=models/value-student-a2-64.txt" $v5 74000 100 build/merge/long990/net64 --shard-size 10 --workers 10
& $py -B tests/run_merge_match.py "value-time990=build/merge/long990/128-sym.txt" $v5 74000 100 build/merge/long990/net128 --shard-size 10 --workers 10
& $py -B tests/run_merge_match.py "value-time990=build/merge/long990/256-sym.txt" $v5 74000 100 build/merge/long990/net256 --shard-size 10 --workers 10
foreach ($name in 'net64','net128','net256') {
    & $py -B tests/review_merge_match.py "build/merge/long990/$name" --limit-ms 990
}
& $py -B tests/compare_merge.py build/merge/long990/net64/summary.json build/merge/long990/net128/summary.json build/merge/long990/net256/summary.json --labels net64 net128 net256
```

`merge-match.exe` 需按 [merge-round1.md](merge-round1.md) 的编译命令从当前源码重新编译；`review_merge_match.py` 默认 `--limit-ms 50` 保持旧日志口径，990 ms 运行显式传入 `--limit-ms 990`。GUI 已用更新后的 990 ms 上限重新构建通过。
