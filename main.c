#ifdef _WIN32
#include <windows.h>
#endif
#include "head.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("Welcome to gobang game!\n");
    printf("欢迎来到五子棋!\n");
    printf("Author: Li Duoran 李朵然\n");
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    char mode_str[16];
    while (1)
    {
        printf("Please select your mode (pvp or pve):\n");
        printf("Your choice: ");
        if (scanf("%15s", mode_str) != 1)
            continue;
        getchar();
        if (strcmp(mode_str, "pvp") == 0 || strcmp(mode_str, "PVP") == 0)
        {
            init_board();
            display_board();
            pvp();
            return 0;
        }

        if (strcmp(mode_str, "pve") == 0 || strcmp(mode_str, "PVE") == 0)
        {
            char color_str[16];
            while (1)
            {
                printf("Please select your color (white or black):\n ");
                printf("Your choice:");

                if (scanf("%15s", color_str) != 1)
                    return 0;
                getchar();
                if (strcmp(color_str, "black") == 0 || strcmp(color_str, "BLACK") == 0)
                {
                    human_color = BLACK;
                    turn = BLACK;
                    init_board();
                    display_board();
                    break;
                }
                if (strcmp(color_str, "white") == 0 || strcmp(color_str, "WHITE") == 0)
                {
                    human_color = WHITE;
                    turn = BLACK;
                    init_board();
                    display_board();
                    break;
                }
                printf("Invalid choice.\n");
            }

            if (human_color == WHITE)
            {
                int center = SIZE / 2;
                place_move(center, center, BLACK);
                printf("AI move: %d %c\n", SIZE - center, (char)('a' + center));
                display_board();
                turn = WHITE;
            }

            pve();
            return 0;
        }
        printf("Unknown mode.\n");
    }

    return 0;
}
