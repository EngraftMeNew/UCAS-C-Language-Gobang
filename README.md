# 五子棋落子引擎

本项目使用6.3 astra许愿式编程实现。

这是一个面向 15×15 棋盘的 C17 静态库。传入棋盘和轮到的颜色，返回建议落点。默认采用连珠规则，黑棋有三三、四四、长连禁手，恰五优先。白棋五连及以上获胜。

## 构建

在 Linux 或 WSL 下使用支持 POSIX 线程的 C 编译器，运行 `make -j` 生成 `build/libgobang.a`。头文件位于 `include/`，实现位于 `src/`。

## 接入示例

将以下代码保存为 `example.c`。坐标从 0 开始，先行后列。示例中黑棋已下天元，由白棋应手。

```c
#include <stdio.h>
#include "ai.h"
#include "board.h"

int main(void)
{
    Board board;
    board_init(&board);
    board_set(&board, 7, 7, CELL_BLACK);

    Move move;
    if (!ai_choose_move(&board, CELL_WHITE, &move))
        return 1;
    printf("%d %d\n", move.row, move.col);
    return 0;
}
```

```sh
cc -std=c17 -Iinclude example.c build/libgobang.a -pthread -o example
./example
```

## 使用说明

- 用 `board_init` 初始化棋盘，用 `board_set` 录入棋子或以 `CELL_EMPTY` 撤子。调用方应保证坐标在 0 至 14 之间。直接改写 `cells` 会破坏棋形缓存。
- 只对尚未结束的局面请求落点。`ai_choose_move` 成功返回 1，无合法落点返回 0。引擎不会修改传入的棋盘。
- 默认启用开局库和 8 个搜索线程，每步最多分配 10 秒，预留 150 毫秒供线程退出和调用方处理结果。命中开局库、找到强制着法或搜索结果稳定时可提前返回。实际墙钟时间受系统调度影响。
- 用 `ai_default_config()` 获取配置，按需调整 `threads`、`time_ms` 或将 `rules` 设为 `RULE_FREESTYLE`，再调用 `ai_choose_move_ex`。正数预算最多 10000 毫秒，非正值表示仅按深度限制搜索。

## 落子策略

- 开局库支持旋转和镜像，部分变化覆盖到第五手。例如黑 H8、白 H7 后，黑棋优先走 G7。
- 试走时只更新四个方向上受影响的棋形，撤子时直接恢复原有的棋形、威胁掩码和分数。引擎分别计算黑棋先走和白棋先走的局面分。活三、冲四和多方向威胁的权重根据自对弈结果校准。
- 优先检查直接成五和必防点，再搜索连续冲四（VCF）与连续威胁（VCT）。对手即将同时制造两个成五点时，会检查交叉防点和远处反冲，并核对黑棋禁手。
- 常规搜索使用迭代加深、Alpha-Beta 剪枝、主变搜索（PVS）、置换表和根节点并行。主搜索更新棋形时会预读子局面的置换表项。
- 并行搜索从第 8 层起，先将上一轮分数减 200 作为试探下界。若所有候选都未超过下界，就取消下界重搜同一深度。时间不足时保留上一次完整搜索的落点。
- 到达常规深度后，双胜点防守最多再延伸 6 层，唯一封堵另行延伸。最后三个空点继续检查胜负，区分满盘和棋与黑棋无合法着。

搜索受候选范围、深度和时间限制，无法保证每一步都是全局最优解。
