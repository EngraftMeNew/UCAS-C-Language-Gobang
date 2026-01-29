#ifndef PATTERN_H
#define PATTERN_H

#include "config.h"

typedef struct
{
    int five;
    int live_four;
    int rush_four;
    int live_three;
    int rush_three;
    int live_two;
    int rush_two;
    int overline;
} PatternStat;

void analyze_point(int row, int col, int color, PatternStat *out);
int score_patterns(const PatternStat *ps);

#endif
