/* SPDX-License-Identifier: MPL-2.0
 * ncurses-pty-probe.c -- Real ncurses + SIGWINCH + UTF-8 box-drawing PTY probe.
 * Compiled with the stock macOS SDK and linked against /usr/lib/libncurses.5.4.dylib.
 */
#define _XOPEN_SOURCE_EXTENDED 1
#include <curses.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

int main(void) {
    struct termios orig_tio, after_tio;
    int have_tio = (tcgetattr(STDIN_FILENO, &orig_tio) == 0);

    setlocale(LC_ALL, "");

    if (initscr() == NULL) {
        fprintf(stderr, "NCURSES-PROBE-FAIL: initscr returned NULL\n");
        return 1;
    }

    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    timeout(5000); /* 5s read timeout so we never hang */

    int has_col = has_colors() ? 1 : 0;
    int num_colors = 0;
    if (has_col) {
        start_color();
        num_colors = COLORS;
        init_pair(1, COLOR_CYAN, COLOR_BLACK);
    }

    int init_cols = COLS;
    int init_lines = LINES;

    box(stdscr, 0, 0);
    if (has_col) attron(COLOR_PAIR(1));
    mvprintw(1, 2, "┌─EDEN-TUI─┐");
    mvprintw(2, 2, "INIT=%dx%d COLORS=%d", init_cols, init_lines, num_colors);
    if (has_col) attroff(COLOR_PAIR(1));
    mvprintw(3, 2, "READY-FOR-RESIZE");
    refresh();

    int resized_cols = 0, resized_lines = 0;
    int got_resize = 0;
    int got_quit = 0;

    for (int i = 0; i < 64; i++) {
        int ch = getch();
        if (ch == ERR) {
            break;
        }
        if (ch == KEY_RESIZE) {
            got_resize = 1;
            resized_cols = COLS;
            resized_lines = LINES;
            clear();
            box(stdscr, 0, 0);
            mvprintw(1, 2, "┌─EDEN-TUI─┐");
            mvprintw(2, 2, "RESIZED=%dx%d", resized_cols, resized_lines);
            refresh();
        } else if (ch == 'q' || ch == 'Q') {
            got_quit = 1;
            break;
        }
    }

    endwin();

    int restored = 0;
    if (have_tio && tcgetattr(STDIN_FILENO, &after_tio) == 0) {
        if ((after_tio.c_lflag & (ICANON | ECHO)) == (orig_tio.c_lflag & (ICANON | ECHO))) {
            restored = 1;
        }
    }

    printf("NCURSES-PROBE-RESULT init=%dx%d resized=%dx%d got_resize=%d got_quit=%d colors=%d restored=%d\n",
           init_cols, init_lines, resized_cols, resized_lines,
           got_resize, got_quit, num_colors, restored);
    fflush(stdout);

    if (init_cols == 80 && init_lines == 24 &&
        got_resize == 1 && resized_cols == 120 && resized_lines == 40 &&
        got_quit == 1 && num_colors >= 256 && restored == 1) {
        return 0;
    }
    return 1;
}
