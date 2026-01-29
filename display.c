#include "head.h"
#include <stdio.h>
#include <string.h>

static const char Display_EmptyBoard[SIZE][SIZE * CHARSIZE + 1] =
    {
        "┏┯┯┯┯┯┯┯┯┯┯┯┯┯┓",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┗┷┷┷┷┷┷┷┷┷┷┷┷┷┛",
};

static char Display_Board[SIZE][SIZE * CHARSIZE + 1];

static const char play1Pic[] = "●";
static const char play1CurrentPic[] = "▲";
static const char play2Pic[] = "◎";
static const char play2CurrentPic[] = "△";

static void put_cell(char rowbuf[], int col, const char *utf8_piece)
{
    int pos = col * CHARSIZE;
    memcpy(&rowbuf[pos], utf8_piece, CHARSIZE);
}

void display_board(void)
{
    for (int r = 0; r < SIZE; r++)
    {
        memcpy(Display_Board[r], Display_EmptyBoard[r], SIZE * CHARSIZE);
        Display_Board[r][SIZE * CHARSIZE] = '\0';
    }

    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            int v = board[r][c];
            if (v == BLACK)
            {
                if (r == last_row_black && c == last_col_black && last_color == BLACK)
                    put_cell(Display_Board[r], c, play1CurrentPic);
                else
                    put_cell(Display_Board[r], c, play1Pic);
            }
            else if (v == WHITE)
            {
                if (r == last_row_white && c == last_col_white && last_color == WHITE)
                    put_cell(Display_Board[r], c, play2CurrentPic);
                else
                    put_cell(Display_Board[r], c, play2Pic);
            }
        }
    }

    for (int r = 0; r < SIZE; r++)
    {
        printf("%2d ", SIZE - r);
        for (int c = 0; c < SIZE; c++)
        {
            fwrite(&Display_Board[r][c * CHARSIZE], 1, CHARSIZE, stdout);
            putchar(' ');
        }
        putchar('\n');
    }
    printf("   ");
    for (int c = 0; c < SIZE; c++)
        printf("%c ", 'a' + c);
    putchar('\n');
}
