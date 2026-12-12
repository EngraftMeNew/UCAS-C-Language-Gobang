#ifndef GOBANG_AI_H
#define GOBANG_AI_H

#include "types.h"

#define AI_DEFAULT_TIME_MS 10000
#define AI_MAX_DEPTH 24
#define AI_MAX_THREADS 32
#define AI_DEFAULT_SOFT_MS AI_DEFAULT_TIME_MS

typedef enum
{
    AI_STOP_NONE = 0,
    AI_STOP_BOOK,
    AI_STOP_FORCED,
    AI_STOP_MATE,
    AI_STOP_STABLE,
    AI_STOP_SOFT_TIME,
    AI_STOP_HARD_TIME,
    AI_STOP_NO_MOVE
} AiStopReason;

typedef struct
{
    int time_ms;             // 单步限时，正值最多 10000 ms，非正表示仅受深度限制
    int max_depth;
    RuleSet rules;
    int threads;
    int extended_defense;
    int soft_move_ms;        // 普通局面软预算；0 表示使用硬上限
    int min_move_ms;         // 低时间下限
    int use_book;            // 是否使用开局库
    int target_game_ms;      // 可选：本 AI 方累计思考目标，0=关闭
    int elapsed_game_ms;     // 调用方传入的已累计思考时间
} AiConfig;

typedef struct
{
    int depth;
    unsigned long long nodes;
    unsigned long long tt_hits;
    unsigned long long cutoffs;
    double elapsed_ms;
    double nps;
    int threads;
    int timed_out;           // 搜索因内部截止时间中断，包含安全余量
    int soft_budget_ms;
    int hard_budget_ms;
    AiStopReason stop_reason;
    int book_hit;
} AiSearchStats;

AiConfig ai_default_config(void);

/* 使用默认单步预算（10 秒）、renju 规则选点。 */
int ai_choose_move(const Board *board, Cell ai_color, Move *move);

/* 限时选点；time_ms <= 0 表示不限时，规则为 renju。 */
int ai_choose_move_timed(const Board *board, Cell ai_color, int time_ms,
                         Move *move, AiSearchStats *stats);

/* 固定最大深度，主要用于测试和可复现实验。 */
int ai_choose_move_depth(const Board *board, Cell ai_color, int depth,
                         Move *move, AiSearchStats *stats);

/* 带配置的通用入口；config 为 NULL 时使用默认配置。 */
int ai_choose_move_ex(const Board *board, Cell ai_color,
                      const AiConfig *config, Move *move,
                      AiSearchStats *stats);

#endif /* GOBANG_AI_H */
