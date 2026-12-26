# 合流第三轮实验

[双线方案](ai-parallel-plan.md)第三轮把 [A 线第二轮](value-net-round2.md)的 64×32 学生（`models/value-student-a2-64.txt`）和 [B 线第二轮](exact-search-round2.md)的四子表剪枝混合搜索组合为四组对照。**主指标「两者都换」对 V5 原搜索的 50 ms 换色胜率为 50.90%（95% 区间 49.10%–52.70%），未达替换门槛。** 「只换网」在两个独立 1,000 对集合上分别取得 52.40% 与 52.55%，是本轮唯一区间下限超过 50% 的候选；「只换搜索」为 50.15%，单线仍为无差异结果。

## 配置与评测

| 名称 | 策略参数 | 说明 |
| --- | --- | --- |
| 原版 | `value-time50=models/value-distilled-v5.txt` | V5 权重 + 原 MoveOnly 50 ms |
| 只换网 | `value-time50=models/value-student-a2-64.txt` | 64×32 学生 + 原 MoveOnly 50 ms |
| 只换搜索 | `hybrid-time50=models/value-distilled-v5.txt` | V5 权重 + 四子表剪枝混合搜索 |
| 两者都换 | `hybrid-time50=models/value-student-a2-64.txt` | 学生 + 四子表剪枝混合搜索 |

- 学生权重沿用第二轮冻结的 `value-student-a2-64`，文本权重 SHA-256 为 `6fe423519ebb8f6428f166a94f678c9633393f7028b03da3006f4a7d0deef091`。混合搜索沿用第二轮冻结的配置：≤6 子先用四子表加剪枝做最多 10 ms 的证明；未证明则排除严格劣势根候选，把剩余整毫秒交给对应权重的 50 ms MoveOnly 搜索；≥7 子直接跑完整 50 ms 搜索。
- 新增成对评测工具 [tests/merge_match.cpp](../tests/merge_match.cpp)：种子固定红蓝布阵与骰序（与 B 线 `hybrid_match.cpp` 相同），每个种子按交换颜色打两局，两局复用布阵和同一骰序前缀；按种子奇偶交替先测的颜色。逐手日志包含子数、证明标记、排除候选数、完成深度与耗时，并在落子前用 `getLegalMoves` 校验合法性。四子表每进程在计时前建表一次（约 2.5–3.8 s、四子数组 186 MiB），建表耗时不计入单步耗时。
- 筛选种子 69000–69199（200 对），主比较使用独立的种子 70200–71199（1,000 对），均未与之前各轮（68101–68499）重叠。每 shard 25 对、8 个进程并发，整轮连续串行执行，期间未运行训练或打标任务。以整对为单元做 40,000 次有放回重采样（种子 20261226）计算 95% 区间；\(p\) 为双胜/双负对数的精确双侧符号检验，未做多重比较校正。主指标「两者都换」预先指定，其余为次级比较。
- 本轮不再调参：三候选沿用第二轮冻结配置。200 对筛选用于在新开局上预检，三组全部进入主比较。

## 200 对筛选

| 候选 | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 胜率（配对 95% 区间） | \(p\) |
| --- | --- | ---: | ---: | ---: |
| 只换网 | 27 / 127 / 46 | 219 / 400 | 54.75%（50.75%–59.00%） | 0.0344 |
| 只换搜索 | 13 / 169 / 18 | 205 / 400 | 51.25%（48.50%–54.00%） | 0.4731 |
| 两者都换 | 26 / 131 / 43 | 217 / 400 | 54.25%（50.25%–58.25%） | 0.0533 |

三组共用 200 对开局与骰序，配对胜率差（百分点）：`search − net` 为 −3.50 [−8.75, +1.75]，`both − net` 为 −0.50 [−3.50, +2.75]，`both − search` 为 +3.00 [−1.75, +7.75]。筛选样本量小，只用于预检。

## 1,000 对主比较

| 候选 | 双负 / 各胜一局 / 双胜 | 胜局 / 局数 | 执红 / 执蓝胜 | 胜率（配对 95% 区间） | \(p\) |
| --- | --- | ---: | ---: | ---: | ---: |
| 只换网 | 150 / 649 / 201 | 1,051 / 2,000 | 563 / 488 | **52.55%（50.75%–54.40%）** | 0.0075 |
| 只换搜索 | 49 / 899 / 52 | 1,003 / 2,000 | 543 / 460 | 50.15%（49.15%–51.15%） | 0.8424 |
| 两者都换 | 162 / 658 / 180 | 1,018 / 2,000 | 546 / 472 | 50.90%（49.10%–52.70%） | 0.3580 |

三组候选共用相同 1,000 对开局、布阵和骰序，均对同一个原版基线（V5 + 原搜索）。以整对为单位对三组得分差做配对重采样：

| 对比（同 1,000 对） | 差值（百分点） | 配对 95% 区间 | 成对更高 / 更低对数 |
| --- | ---: | ---: | ---: |
| both − net | −1.65 | [−3.20, −0.15] | 88 / 113 |
| both − search | +0.75 | [−1.30, +2.80] | 200 / 177 |
| search − net | −2.40 | [−4.50, −0.35] | 171 / 212 |

## 选步耗时与深度

下表双方均为主比较对局内的实际选步。完成深度中位数只统计未直接证明的搜索选步；直接证明的手不产生搜索深度。P95、最大耗时单位为 ms，超 50 ms 为单步耗时超过 50,000 µs 的手数（多数是 0.05–0.15 ms 的计时循环开销）。

| 匹配 | 一方 | 总手数 | 直接证明 | 完成深度中位数（整体 / 1–6 / 7–12 / 13+） | 后备 | P95 | 最大 | 超 50 ms |
| --- | --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 只换网 | 只换网 | 16,416 | 0 | 5 / 4 / 5 / 7 | 0 | 50.134 | 50.868 | 14,020 |
| 只换网 | 原版 | 16,365 | 0 | 5 / 5 / 6 / 8 | 0 | 50.134 | 50.401 | 13,968 |
| 只换搜索 | 只换搜索 | 16,466 | 4,022 | 5 / 5 / 6 / 7 | 0 | 50.112 | 50.541 | 11,709 |
| 只换搜索 | 原版 | 16,463 | 0 | 5 / 5 / 6 / 8 | 0 | 50.115 | 51.580 | 13,982 |
| 两者都换 | 两者都换 | 16,361 | 3,991 | 5 / 4 / 5 / 6 | 0 | 50.166 | 50.965 | 11,648 |
| 两者都换 | 原版 | 16,343 | 0 | 5 / 5 / 6 / 8 | 0 | 50.179 | 50.546 | 13,876 |

主比较六方全部后备选步为 0，P95 在 50.112–50.179 ms，候选最大耗时 50.965 ms；对手侧最大为 51.580 ms（只换搜索匹配中的一手原版）。学生网络在 50 ms 下完成深度中位数比 V5 低一层（分阶段 4 / 5 / 7 对 5 / 6 / 8；混合搜索未证明部分同样低一层）。

混合搜索只作用于 ≤6 子。下表为两组混合候选侧的材料分组：

| 配置 | 子数 | 手数 | 直接证明 | 未证明深度中位数 | 中位 / P95 / 最大 ms | 超 50 ms |
| --- | --- | ---: | ---: | ---: | --- | ---: |
| 只换搜索 | ≥7 | 11,987 | 0 | 5 | 50.081 / 50.117 / 50.541 | 11,709 |
| 只换搜索 | 5–6 | 3,431 | 2,974（86.7%） | 7 | 1.037 / 49.243 / 49.794 | 0 |
| 只换搜索 | 2–4 | 1,048 | 1,048（100%） | — | 0.826 / 1.095 / 1.579 | 0 |
| 两者都换 | ≥7 | 11,927 | 0 | 5 | 50.090 / 50.179 / 50.965 | 11,648 |
| 两者都换 | 5–6 | 3,369 | 2,926（86.9%） | 6 | 1.178 / 49.291 / 49.981 | 0 |
| 两者都换 | 2–4 | 1,065 | 1,065（100%） | — | 0.904 / 1.404 / 2.453 | 0 |

## 固定裁判决策损失

两个固定样本分开统计，均用当前 `endgame.exe` 的 `hybrid` 入口在 50 ms 总时限下运行四组配置，四子表建表在计时前完成：

- **475 手五六子界裁判样本**：来自 B 线第二轮的 `build/round2/four/coverage`，裁判区间由不剪枝四子表 `all` 模式（12 层、每轮 15 万节点）给出，475 手中有 39 手裁判本身未决。配置无法证明的手按区间给出损失上下界。
- **923 手全候选精确样本**：来自 A 线第二轮 `build/a2/test` 的 933 手中全部候选精确的 923 手，来自 275 局；损失为精确值之差。

475 手样本（单位：个百分点；中位/P95/最大耗时单位 ms）：

| 配置 | 直接证明 | 已证最优 | 已证错误 | 其中大错（>5 个百分点） | 未决 | 平均损失区间 | 中位 / P95 / 最大 | 超 50 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: |
| 原版 | 0 | 405 | 31 | 8 | 39 | 0.291–1.150 | 50.081 / 50.170 / 51.703 | 395 |
| 只换网 | 0 | 411 | 25 | 5 | 39 | 0.128–0.898 | 50.074 / 50.111 / 50.237 | 399 |
| 只换搜索 | 410 | 428 | 8 | 2 | 39 | 0.042–0.838 | 1.097 / 49.233 / 49.428 | 0 |
| 两者都换 | 406 | 427 | 9 | 1 | 39 | 0.021–0.782 | 1.161 / 49.258 / 49.480 | 0 |

以原版所选走法为基准，对改走的局面用同一裁判计算走法胜率增益区间（对全部 475 手等权平均，单位百分点）：

| 相对原版 | 改走 | 更好 | 更差 | 等值 | 未决 | 平均增益区间 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 只换网 | 31 | 13 | 6 | 1 | 11 | [−0.070, +0.485] |
| 只换搜索 | 46 | 24 | 0 | 14 | 8 | [+0.087, +0.469] |
| 两者都换 | 56 | 26 | 3 | 14 | 13 | [+0.012, +0.620] |

923 手精确样本：

| 配置 | 直接证明 | 已证最优 | 已证错误 | 平均损失（百分点） | 中位 / P95 / 最大 ms | 超 50 ms |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| 原版 | 0 | 921 | 2 | 0.00217 | 11.818 / 50.124 / 50.302 | 328 |
| 只换网 | 0 | 919 | 4 | 0.00532 | 13.320 / 50.099 / 50.265 | 333 |
| 只换搜索 | 917 | 923 | 0 | 0 | 0.950 / 1.852 / 50.088 | 3 |
| 两者都换 | 918 | 923 | 0 | 0 | 0.866 / 1.364 / 50.089 | 3 |

精确样本上只换网相对原版改走 3 手（0 更好、2 更差、1 等值），平均增益 −0.00315 个百分点；只换搜索与两者都换各改走 96 手（2 更好、0 更差、94 等值），平均增益 +0.00217 个百分点。限时决策对机器负载敏感，复跑时已证错误数在小范围内波动（例如 475 手样本 V5 已证错误在 30–31、四子混合在 5–8，V5 大错在 6–8、混合组大错在 1–2），方向与上表一致。

## 分析

- **主指标组合版未达替换门槛。** 「两者都换」对 V5 原版的换色胜率为 50.90%（配对区间 49.10%–52.70%，\(p=0.358\)），既不显著高于 50%，也未达到方案建议的「区间下限超过 50%」条件。单项比较中，`both − net` 为 −1.65 个百分点（配对区间 −3.20 至 −0.15，不含零），`both − search` 为 +0.75 个百分点（区间含零）：组合版在与只换网的配对比较中反而更低，没有显示出两项改动的叠加收益，点估计也不如只换网。
- **只换网在两个独立 1,000 对集合上复现正收益。** 本轮 52.55%（50.75%–54.40%，\(p=0.0075\)），与 A 线第二轮确认集 52.40%（50.60%–54.20%）一致。虽然 64×32 学生使 50 ms 完成深度中位数降低一层（分阶段 4 / 5 / 7 对 V5 的 5 / 6 / 8），且不增加后备选步，价值精度收益仍体现在整局胜率上。按方案建议的替换条件（换色胜率区间下限超过 50%、耗时与后备满足部署预算），本轮四组中只有只换网达标；本轮不修改默认实战配置，是否切换为新的默认权重建议另行确认。
- **只换搜索仍是零结果，且与只换网配对比较为显著更差。** 本轮 50.15%（49.15%–51.15%，\(p=0.842\)），与 B 线第二轮 200 对的 51.0% 同向无差异；`search − net` 为 −2.40 个百分点（区间 −4.50 至 −0.35）。机制上，混合搜索只在 ≤6 子选步生效：主比较约 27.1%–27.2% 的候选选步来自 ≤6 子，直接证明占全部选步约 24.4%，其中 5–6 子约 86.7%–86.9% 直接证明、2–4 子 100% 直接证明，≥7 子行为与原搜索完全相同（含学生匹配中由于学生推理较慢造成的深度差）。在随机布阵对局里，大多数五六子局面 V5 原搜索已能搜到中位深度 8，证明搜索替换的决策占比有限，因此 475 手样本上「已证错误 31 → 8」的决策改善没有转化为整局胜率。
- **固定样本决策损失与整局胜率继续脱钩。** 在偏向五六子的 475 手样本上，只换搜索与两者都换把原版已证错误从 31 降到 8–9、大错从 8 降到 1–2，平均损失下界从 0.291 降到 0.021–0.042 个百分点；但整局胜率分别为 50.15% 与 50.90%。只换网在该样本也有小幅改善（已证错误 31 → 25、大错 8 → 5），在偏向小距离残局的 923 手精确样本上反而略差（已证错误 2 → 4，损失 0.00217 → 0.00532 个百分点），却在主比较取得 52.55%。这与前几轮容量、深度和标签实验的结论一致：离线 MSE 或局部残局损失不能替代独立换色对局作为棋力判据。

## 局限

- 主比较只覆盖本地随机布阵的 1,000 对换色对局（随机布阵、原版 MoveOnly 对手），不是 Botzone 的布阵分布和多样对手；每项区间宽度约 ±1.8 个百分点，非显著不等于无差异。
- 只测试冻结的一组学生（64×32、种子 68011）和一组混合搜索（四子表、剪枝、10 ms 证明上限）。未测试 32×16 学生与混合搜索的组合，也未调整证明时间或启用难度预估提前交回 V5。
- 对局使用 8 个进程并发跑分片，单步耗时会受机器负载影响；表中已给出 P95、最大值和超 50 ms 手数，同一策略跨运行会有小幅波动。四子表建表 2.5–3.8 s 与约 186 MiB 内存未计入单步耗时，单文件提交的初始化和表大小核算仍未解决。
- 475 手裁判样本中 39 手未决，配对增益区间含「未决」项；923 手精确样本来自 V5 search3 自对弈的小距离残局，两类样本都不代表整局决策分布；限时决策复跑有少量手数波动，表中为单次记录。
- 三个候选共用相同开局种子分别对原版比赛，候选间差值为基于共同种子的配对重采样，不是候选直接对弈；次级比较未做多重比较校正。

## 产物与复现

工作树为 `.worktrees/merge`（分支 `experiment/merge`）。新增源码与脚本：`tests/merge_match.cpp`、`tests/run_merge_match.py`、`tests/review_merge_match.py`、`tests/compare_merge.py`、`tests/review_merge_decisions.py`。本地产物在 Git 忽略的 `build/merge/`：

- 对局日志与汇总：`screen-{net,search,both}/`、`main-{net,search,both}/{match-*.csv,shard-*.log,summary.json,review.txt}`，配对差值 `screen-compare.json`、`main-compare.json`；冒烟记录 `smoke-{net,search,both}/`。
- 固定裁判样本副本与结果：`judge/coverage/{sample.txt,sample.csv}`（来自 `.worktrees/exact-search/build/round2/four/`）、`judge/exact/{sample.txt,sample.csv}`（来自 `.worktrees/value-net/build/a2/test/`），结果 `decisions-coverage/` 与 `decisions-exact/`（各自含四组输出 CSV、`summary.json`、`sample.txt`）。

在本 worktree 根目录运行（PowerShell 语法；Python 为安装 PyTorch 的 `einstein-ai` 环境，脚本本身只用标准库）：

```powershell
$gxx = 'C:\msys64\ucrt64\bin\g++.exe'
$flags = @('-std=c++17','-Wall','-Wextra','-Wpedantic','-O3','-static','-I.')
$src = @('game.cpp','endgame.cpp','hybrid.cpp','ai.cpp','network.cpp','value.cpp','value-search.cpp')
New-Item -ItemType Directory -Force build/merge | Out-Null
& $gxx @flags game.cpp endgame.cpp tests/endgame_rules.cpp -o build/merge/rules.exe
& build/merge/rules.exe --four
& $gxx @flags @src tests/merge_match.cpp -o build/merge/merge-match.exe
& $gxx @flags @src tests/endgame.cpp -o build/merge/endgame.exe
$py = 'D:\Dev\conda\envs\einstein-ai\python.exe'
$v5 = 'value-time50=models/value-distilled-v5.txt'
$net = 'value-time50=models/value-student-a2-64.txt'
$search = 'hybrid-time50=models/value-distilled-v5.txt'
$both = 'hybrid-time50=models/value-student-a2-64.txt'
New-Item -ItemType Directory -Force build/merge/judge/coverage, build/merge/judge/exact | Out-Null
Copy-Item ../exact-search/build/round2/four/coverage.txt build/merge/judge/coverage/sample.txt
Copy-Item ../exact-search/build/round2/four/coverage.csv build/merge/judge/coverage/sample.csv
Copy-Item ../value-net/build/a2/test/sample.txt build/merge/judge/exact/sample.txt
Copy-Item ../value-net/build/a2/test/sample.csv build/merge/judge/exact/sample.csv
& $py -B tests/run_merge_match.py $net $v5 69000 200 build/merge/screen-net --workers 8
& $py -B tests/run_merge_match.py $search $v5 69000 200 build/merge/screen-search --workers 8
& $py -B tests/run_merge_match.py $both $v5 69000 200 build/merge/screen-both --workers 8
& $py -B tests/run_merge_match.py $net $v5 70200 1000 build/merge/main-net --workers 8
& $py -B tests/run_merge_match.py $search $v5 70200 1000 build/merge/main-search --workers 8
& $py -B tests/run_merge_match.py $both $v5 70200 1000 build/merge/main-both --workers 8
foreach ($name in 'net','search','both') {
    & $py -B tests/review_merge_match.py "build/merge/main-$name"
}
& $py -B tests/compare_merge.py build/merge/main-net/summary.json build/merge/main-search/summary.json build/merge/main-both/summary.json --labels net search both --json build/merge/main-compare.json
& $py -B tests/review_merge_decisions.py build/merge/judge/coverage/sample.txt build/merge/judge/coverage/sample.csv --out build/merge/decisions-coverage
& $py -B tests/review_merge_decisions.py build/merge/judge/exact/sample.txt build/merge/judge/exact/sample.csv --out build/merge/decisions-exact --exact-only
```

（以上 `screen-*`、`main-*` 与 `decisions-*` 输出目录需为新建空目录；复现时删除旧目录或更换路径。）原始日志不变，可用 `review_merge_match.py` 的 `--resamples`、`--bootstrap-seed` 重算区间。
