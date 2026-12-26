# B 线第二轮实验

四子全表显著提高了五六子残局的证明覆盖率。固定 V5 权重，四子表加剪枝的混合策略在 200 对换色开局中赢了 204/400 局。按整对重采样的 95% 区间为 49.25%–52.75%，暂时保留原实战版本。

## 从三子扩到四子

[求解器](../endgame.cpp)默认沿用[第一轮](exact-search-round1.md)的三子表。开启 `--four` 后，双方各按自己的前进方向编码，存活掩码和以 24 为底的坐标确定单方布局。编号反转共用索引，单子忽略编号。只允许双方共同转置，第一方布局转置后不变时用另一方打破平局。2 对 2 由行动方索引行，1 对 3 由单子方索引行，后者按谁先走分成两表。

四子共有 9,799,770 个规范局面，其中 2 对 2 占 7,233,930 个，1 对 3 和 3 对 1 各占 1,282,920 个。以 $6^{32}$ 为统一分母，128 位整数数组占 186.44 MiB，包含双方落在同一格等未用槽位。本机建表约 2.4–3.8 秒，单进程抽测峰值工作集 209.26 MiB。以下单步计时都在建表后开始。适合常驻进程和离线裁判，每手重启时无法把建表放进 50 ms。

[规则测试](../tests/endgame_rules.cpp)独立枚举规范局面，用 game.cpp 对六个骰点分别生成走法、处理吃子与胜负。全部四子局面和 366,806 个二三子定向局面通过 Bellman 方程检查。另取一手六子实战，检查 16 种方向、编号和换色组合在每轮 1、128、500,000 节点下的区间。开启或关闭剪枝，四子表都完整复现了旧精确集 365 手的 1,289 个候选分数。

## 证明覆盖

`--prune` 在内部节点利用同一棋子的其他走法。已有走法保证胜率 $b$ 时，若新走法给对手的胜率下界达到 $1-b$，该走法至多追平。可由缓存直接判定，也可在部分骰点已求值时提前判定。未算的棋子保留 $[0,1]$，提前返回的下界不会冒充完整深度的缓存。

沿用 475 手五六子局面。离线 all 模式在根走法后最多搜 12 层，每轮最多展开 15 万节点。可判定指能证明旧日志 m50 最优或严格次优。未决宽度指剩下无法判定的手中，单步损失区间的平均宽度，单位为胜率百分点。

| 离线配置 | 展开节点 | 全候选精确 | 证明任一最优走法 | 可判定 m50 | 未决宽度 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 三子表，第一轮 | 94,588,522 | 238 | 386 | 389 | 17.34 |
| 四子表 | 82,316,913 | 266 | 436 | 437 | 7.81 |
| 四子表加剪枝 | 72,978,680 | 273 | 440 | 441 | 8.06 |

剪枝触发 3,258,225 次，展开节点较四子表减少 11.34%。限时 choice 模式一旦证明走法就停。下表 10、50 ms 使用同一可执行文件连续复测，500 ms 用各配置首次测试结果。各档统计相互独立。

| 配置 | 10 ms 证明 | 50 ms 证明 | 50 ms 可判定 m50 | 50 ms 未决宽度 | 500 ms 证明 | 500 ms 可判定 m50 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 三子表 | 317 | 390 | 379 | 17.82 | 444 | 432 |
| 四子表 | 393 | 439 | 427 | 10.48 | 460 | 449 |
| 四子表加剪枝 | 395 | 442 | 431 | 11.38 | 463 | 452 |

## 固定裁判评价 50 ms 选步

[混合策略](../hybrid.cpp)仅在六子及以下尝试证明，最多用 10 ms。未证明时排除严格劣势走法，剩余整毫秒交给 V5 MoveOnly。七子以上和基线都给 V5 完整 50 ms。这里重新运行 V5，与上表固定的 m50 分开统计。

统一用不剪枝的四子 all 结果评判，损失大于 5 个百分点计为大错。裁判与混合策略共用精确表代码，裁判不读取策略本次搜索产生的界。

| 策略 | 直接证明 | 已证最优 | 已证错误 | 其中大错 | 未决 | 耗时中位数 / P95，ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| V5 | 0 | 409 | 27 | 6 | 39 | 50.09 / 50.13 |
| 三子混合 | 329 | 412 | 25 | 7 | 38 | 2.52 / 49.35 |
| 四子混合 | 393 | 425 | 11 | 3 | 39 | 1.59 / 49.37 |
| 四子混合加剪枝 | 402 | 424 | 12 | 3 | 39 | 1.40 / 49.31 |

### 同一手的走法胜率差

直接比较混合策略与 V5 实际选中的走法，选步相同记零。将三组分歧中至少一个所选分数未精确的 24 手合并，用不剪枝的四子 all 再算一次，每手上限 2 秒、20 层、每轮 500 万节点，与原区间取交集。两步的胜率区间分别为 $[L_1,U_1]$ 和 $[L_0,U_0]$ 时，增益在 $[L_1-U_0,U_1-L_0]$ 内。

| 相对 V5 | 改走 | 更好 | 更差 | 等值 | 未决 | 全部 475 手平均增益，百分点 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 三子混合 | 32 | 7 | 7 | 16 | 2 | [−0.01795, +0.00066] |
| 四子混合 | 33 | 17 | 0 | 14 | 2 | [+0.08214, +0.09893] |
| 四子混合加剪枝 | 35 | 16 | 2 | 14 | 3 | [+0.08247, +0.10516] |

这是固定样本、固定选步在后续最优应对下的单步增益界，表中端点四舍五入。两种四子策略都取得正增益，单独加入剪枝的选步收益还不明确。

## 200 对换色筛选

[对局工具](../tests/hybrid_match.cpp)固定种子 68300–68499。每个种子分别打乱红蓝布阵，两局沿用相同布阵和骰序，双方交换颜色。按种子奇偶交替先测的颜色，四个进程各跑 50 对。四子混合加剪枝赢下两局的有 9 对，各赢一局的有 186 对，连输两局的有 5 对。[统计脚本](../tests/review_hybrid_match.py)核对骰序和终局，以整对为单位有放回重采样 10,000 次。

| 阶段 | V5 手数 | 混合手数 | 混合直接证明 | 中位耗时，V5 → 混合，ms | P95，V5 → 混合，ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| ≥7 子 | 2,478 | 2,473 | 0 | 50.11 → 50.11 | 50.18 → 50.19 |
| 5–6 子 | 675 | 679 | 574 | 50.10 → 1.40 | 50.17 → 49.37 |
| 2–4 子 | 224 | 229 | 229 | 0.80 → 1.02 | 50.12 → 1.66 |

双方均未出现 V5 一层都未完成的后备选步。全局最大耗时分别为 53.73 和 53.27 ms。混合组超过 50 ms 的 2,420 手全部发生在七子以上。五六子中混合组还有 105 手交回 V5，这部分完成深度中位数为 6。下一步可用局面特征预估哪些手在 10 ms 内难以证明，测提前交回 V5 能否减少这部分损失。

## 复现

在 B 线工作树根目录运行。复盘需要主工作区的本地 proof 文件。规则检查和换色对局可独立运行。编译时保留断言。限时结果受机器负载影响。

```powershell
$dir = "build/round2"
New-Item -ItemType Directory -Force $dir | Out-Null
$flags = @("-std=c++17","-Wall","-Wextra","-Wpedantic","-O3","-static","-I.")
$src = @("game.cpp","endgame.cpp","hybrid.cpp","ai.cpp","network.cpp","value.cpp","value-search.cpp")
g++ @flags game.cpp endgame.cpp tests/endgame_rules.cpp -o "$dir/rules.exe"
& "$dir/rules.exe" --four
g++ @flags @src tests/endgame.cpp -o "$dir/solver.exe"
g++ @flags @src tests/hybrid_match.cpp -o "$dir/hybrid-match.exe"

$proof = "../../build/botzone-phase1/analysis-v1/proof"
$review = @("-B","tests/review_endgames.py",$proof,"--exe","$dir/solver.exe")
python @review --out "$dir/three" --runs coverage choice10 choice50 choice500
python @review --out "$dir/four" --four --runs reference coverage choice10 choice50 choice500
python @review --out "$dir/pruned" --four --prune --runs reference coverage choice10 choice50 choice500

$hybrid = @("-B","tests/review_hybrid.py","--exe","$dir/solver.exe","--sample","coverage","--judge","$dir/four")
python @hybrid --out "$dir/three" 0 10
python @hybrid --out "$dir/four" --four 10
python @hybrid --out "$dir/pruned" --four --prune 10
$logs = @("$dir/three/coverage-hybrid-0.csv","$dir/three/coverage-hybrid-10.csv","$dir/four/coverage-hybrid-10.csv","$dir/pruned/coverage-hybrid-10.csv")
python @hybrid --out "$dir/rescore" --refine @logs

# Run the same seed range in one process, or split it into four batches of 50.
& "$dir/hybrid-match.exe" models/value-distilled-v5.txt 68300 200 "$dir/matches.csv"
python -B tests/review_hybrid_match.py "$dir/matches.csv"
```

本次使用的本地文件在 `build/round2/`。10 和 50 ms 的同版本复测在 `repeat-three/`、`repeat-four/`、`repeat-pruned/`。三子表原始覆盖和 500 ms 数据在 `build/review/`。对局日志为 `match-68300.csv`、`match-68350.csv`、`match-68400.csv` 和 `match-68450.csv`，可一起传给统计脚本。
