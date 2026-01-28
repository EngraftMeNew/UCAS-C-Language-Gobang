#ifndef PATTERN_H
#define PATTERN_H

#include "config.h"

typedef struct
{
    int live_four;
    int rush_four;
    int live_three;
    int jump_three;
    int sleep_three;
    int live_two;
    int sleep_two;
} PatternStat;

extern const char *pattern_live_four;
extern const char *pattern_rush_four;
extern const char *pattern_live_three;
extern const char *pattern_jump_three;
extern const char *pattern_sleep_three;
extern const char *pattern_live_two;
extern const char *pattern_sleep_two;

extern int g_kill_profile_active;
extern long long g_kill_line_ns;
extern long long g_kill_line_calls;
extern long long g_kill_match_ns;
extern long long g_kill_match_calls;

int extract_line_segment(int row, int col, int dx, int dy, int color, char line[LINE_LEN + 1], int *center_idx);
int match_pattern(const char *line, int center_idx, const char *pattern);
void analyze_line_shapes(int row, int col, int color, int dx, int dy, PatternStat *out);
void analyze_point_shapes(int row, int col, int color, PatternStat *out);
int score_patterns(const PatternStat *ps);

#endif
