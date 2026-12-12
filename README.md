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

## 算法

引擎增量更新四个方向上的棋形，先检查直接胜点和必防点，再搜索连续冲四（VCF）与连续威胁（VCT）。常规搜索使用迭代加深、Alpha-Beta 剪枝、主变搜索（PVS）、置换表和根节点并行。候选数量和搜索深度有限，无法保证每一步都是全局最优解。
