#include "head.h"
#include <assert.h>
#include <string.h>
#include <time.h>

const char *pattern_live_four = "011110";
const char *pattern_rush_four = "011112|211110|10111|11011|11101";
const char *pattern_live_three = "011100|001110";
const char *pattern_jump_three = "011010|010110";
const char *pattern_sleep_three = "0011120|0211100|2011100|0011200|0021100|0101120|0121000|0101210|0110120|0211010|0102110";
const char *pattern_live_two = "001100|001010|010100";
const char *pattern_sleep_two = "001120|021100|201100|001102|010120|021010|010210|010102";

int g_kill_profile_active = 0;
long long g_kill_line_ns = 0;
long long g_kill_line_calls = 0;
long long g_kill_match_ns = 0;
long long g_kill_match_calls = 0;

static inline long long now_ns_local(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int extract_line_segment(int row, int col, int dx, int dy, int color, char line[LINE_LEN + 1], int *center_idx)
{
    long long t0 = 0;
    if (g_kill_profile_active)
        t0 = now_ns_local();
    int idx = 0;
    int max_k = LINE_LEN / 2;
    for (int k = -max_k; k <= max_k; k++)
    {
        int r = row + k * dy;
        int c = col + k * dx;
        char ch;
        if (!is_in_board(r, c))
        {
            ch = '3';
        }
        else if (board[r][c] == EMPTY)
        {
            ch = '0';
        }
        else if (board[r][c] == color)
        {
            ch = '1';
        }
        else
        {
            ch = '2';
        }
        line[idx++] = ch;
    }
    line[idx] = '\0';
    *center_idx = max_k;
    if (g_kill_profile_active)
    {
        g_kill_line_ns += now_ns_local() - t0;
        g_kill_line_calls++;
    }
    return idx;
}

int match_pattern(const char *line, int center_idx, const char *pattern)
{
    if (!line || !pattern)
        return 0;

    long long t0 = 0;
    if (g_kill_profile_active)
        t0 = now_ns_local();
    char norm[LINE_LEN + 1];
    int n = (int)strlen(line);
    for (int i = 0; i < n; i++)
        norm[i] = (line[i] == '3') ? '2' : line[i];
    norm[n] = '\0';

    unsigned int used_masks[LINE_LEN * 8] = {0};
    int used_cnt = 0;
    int cnt = 0;
    const char *p = pattern;
    while (*p)
    {
        const char *q = p;
        while (*q && *q != '|')
            q++;
        int m = (int)(q - p);

        if (m > 0)
        {
            for (int s = 0; s + m <= n; s++)
            {
                if (!(s <= center_idx && center_idx < s + m))
                    continue;

                int ok = 1;
                for (int k = 0; k < m; k++)
                {
                    if (norm[s + k] != p[k])
                    {
                        ok = 0;
                        break;
                    }
                }
                if (ok)
                {
                    unsigned int mask = 0;
                    for (int k = 0; k < m; k++)
                    {
                        if (norm[s + k] == '1')
                            mask |= 1u << (s + k);
                    }
                    int seen = 0;
                    for (int i = 0; i < used_cnt; i++)
                    {
                        if (used_masks[i] == mask)
                        {
                            seen = 1;
                            break;
                        }
                    }
                    if (!seen)
                    {
                        if (used_cnt < (int)(sizeof(used_masks) / sizeof(used_masks[0])))
                            used_masks[used_cnt++] = mask;
                        cnt++;
                    }
                }
            }
        }
        p = (*q == '|') ? (q + 1) : q;
    }
    if (g_kill_profile_active)
    {
        g_kill_match_ns += now_ns_local() - t0;
        g_kill_match_calls++;
    }
    return cnt;
}

void analyze_line_shapes(int row, int col, int color, int dx, int dy, PatternStat *out)
{
    char line[LINE_LEN + 1];
    int center = 0;
    extract_line_segment(row, col, dx, dy, color, line, &center);

    out->live_four += match_pattern(line, center, pattern_live_four);
    out->rush_four += match_pattern(line, center, pattern_rush_four);
    out->live_three += match_pattern(line, center, pattern_live_three);
    out->jump_three += match_pattern(line, center, pattern_jump_three);
    out->sleep_three += match_pattern(line, center, pattern_sleep_three);
    out->live_two += match_pattern(line, center, pattern_live_two);
    out->sleep_two += match_pattern(line, center, pattern_sleep_two);
}

void analyze_point_shapes(int row, int col, int color, PatternStat *out)
{
    assert(out != NULL);
    out->live_four = out->rush_four = out->live_three = 0;
    out->jump_three = out->sleep_three = 0;
    out->live_two = out->sleep_two = 0;
    for (int i = 0; i < 4; i++)
    {
        analyze_line_shapes(row, col, color, dirs[i][0], dirs[i][1], out);
    }
}

int score_patterns(const PatternStat *ps)
{
    int s = 0;
    int three_cnt = ps->live_three + ps->jump_three;

    s += ps->live_four * 1000000;
    s += ps->rush_four * 200000;
    s += ps->live_three * 20000;
    s += ps->jump_three * 12000;
    s += ps->sleep_three * 3000;
    s += ps->live_two * 800;
    s += ps->sleep_two * 200;

    if (three_cnt >= 2)
        s += 80000;
    if (ps->rush_four > 0 && three_cnt > 0)
        s += 150000;
    if (ps->rush_four >= 2)
        s += 200000;
    if (ps->live_four > 0 && (ps->rush_four > 0 || three_cnt > 0))
        s += 300000;
    return s;
}
