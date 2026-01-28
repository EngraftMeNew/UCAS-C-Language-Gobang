#ifndef MOVEGEN_H
#define MOVEGEN_H

#include "head.h"

typedef struct
{
    int r;
    int c;
    int threat;
} Move;

int has_neighbor(int row, int col, int radius);
int collect_immediate_wins(int color, int out[][2], int limit);
int collect_immediate_wins_local(int color, int base_r, int base_c, int radius, int out[][2], int limit);
int collect_immediate_live_four(int color, int out[][2], int limit);
int collect_immediate_rush_four(int color, int out[][2], int limit);
int generate_candidates_radius(int color, int radius, int out_list[SIZE * SIZE][2]);
int generate_candidates(int color, int out_list[SIZE * SIZE][2]);
int generate_attack_moves(int atk_color, Move moves[], int max_moves);
int generate_forced_defenses(int atk_color, int def_color, int last_r, int last_c, Move moves[], int max_moves);

#endif
