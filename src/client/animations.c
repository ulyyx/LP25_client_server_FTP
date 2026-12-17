#include "animations.h"
#include <stdio.h>

enum {
    PAIR_MARIO = 1,
    PAIR_SONIC = 2,
    PAIR_INFO  = 3,
    PAIR_BOX   = 4
};

static int clamp_int(int val, int min_val, int max_val) {
    if (val < min_val) {
        return min_val;
    }
    if (val > max_val) {
        return max_val;
    }
    return val;
}

static double clamp_double(double val, double min_val, double max_val) {
    if (val < min_val) {
        return min_val;
    }
    if (val > max_val) {
        return max_val;
    }
    return val;
}

anim_metrics_t compute_anim_metrics(const anim_state_t *state) {
    anim_metrics_t metrics = {1, 1, 90, 0};
    double safe_rate;
    double safe_eta;
    int raw_pkgs;
    int trips;

    if (state == NULL) {
        return metrics;
    }

    safe_rate = (state->throughput_bps > 1.0) ? state->throughput_bps : 1024.0;
    safe_eta = (state->estimated_sec > 0.05) ? state->estimated_sec : 0.05;

    raw_pkgs = (int)(safe_eta * 2.0) + (int)(safe_rate / 262144.0);
    metrics.package_count = clamp_int(raw_pkgs, 1, 8);

    trips = (int)(safe_eta * 1.5) + (int)(safe_rate / 131072.0);
    metrics.round_trips = clamp_int(trips, 1, 12);

    if (state->mode == ANIM_MODE_COMPRESSED) {
        metrics.frame_delay_ms = clamp_int((int)(120000.0 / safe_rate) + 25, 25, 130);
    } else {
        metrics.frame_delay_ms = clamp_int((int)(240000.0 / safe_rate) + 55, 55, 210);
    }

    metrics.anim_tick = (int)(clamp_double(state->progress, 0.0, 1.0) * 100.0);
    return metrics;
}

static void draw_track(WINDOW *win, int y, int start_x, int end_x) {
    int x;

    wattron(win, COLOR_PAIR(PAIR_INFO));
    for (x = start_x; x <= end_x; ++x) {
        mvwaddch(win, y, x, ((x + y) % 2 == 0) ? '=' : '-');
    }
    wattroff(win, COLOR_PAIR(PAIR_INFO));
}

static void draw_mario_scene(WINDOW *win, int top_y, int start_x, int end_x, const anim_state_t *state, anim_metrics_t metrics, int tick) {
    int span = end_x - start_x;
    double p = clamp_double(state->progress, 0.0, 1.0);
    int mario_x = start_x + (int)(p * (double)(span - 8));
    int delivered = (int)(p * (double)metrics.package_count);
    int remaining = metrics.package_count - delivered;
    int i;

    if (span < 16) {
        return;
    }

    mario_x = clamp_int(mario_x, start_x, end_x - 8);
    draw_track(win, top_y + 3, start_x, end_x);

    wattron(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    for (i = 0; i < remaining; ++i) {
        int px = start_x + i * 3;
        if (px + 2 < mario_x) {
            mvwprintw(win, top_y + 2, px, "[#]");
        }
    }
    wattroff(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);

    wattron(win, COLOR_PAIR(PAIR_MARIO) | A_BOLD);
    if (p < 1.0) {
        /* Casquette rouge [M], visage + moustache (-o-), salopette et pas animes */
        mvwprintw(win, top_y,     mario_x, (tick % 2 == 0) ? " _[M]_ " : "_[M]_  ");
        mvwprintw(win, top_y + 1, mario_x, (tick % 2 == 0) ? " (-o-) " : "  (-o-)" );
        mvwprintw(win, top_y + 2, mario_x, (tick % 2 == 0) ? "/|===|\\" : "| |===| ");
    } else {
        int fin_x = end_x - 8;
        mvwprintw(win, top_y,     fin_x, " _[M]_ ");
        mvwprintw(win, top_y + 1, fin_x, "\\(-o-)/");
        mvwprintw(win, top_y + 2, fin_x, " |===| ");
    }
    wattroff(win, COLOR_PAIR(PAIR_MARIO) | A_BOLD);

    wattron(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    for (i = 0; i < delivered; ++i) {
        int px = end_x - 2 - i * 3;
        if (px > mario_x + 7) {
            mvwprintw(win, top_y + 2, px - 1, "[#]");
        }
    }
    wattroff(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
}

static void draw_sonic_scene(WINDOW *win, int top_y, int start_x, int end_x, const anim_state_t *state, anim_metrics_t metrics, int tick) {
    int span = end_x - start_x;
    double p = clamp_double(state->progress, 0.0, 1.0);
    double cycle = p * (double)metrics.round_trips;
    int leg = (int)cycle;
    double frac = cycle - (double)leg;
    int going_right = (leg % 2 == 0);
    int delivered = (int)(p * (double)metrics.package_count);
    int sonic_x;
    int i;

    if (span < 16) {
        return;
    }

    draw_track(win, top_y + 3, start_x, end_x);

    wattron(win, COLOR_PAIR(PAIR_SONIC) | A_BOLD);
    if (going_right) {
        sonic_x = start_x + (int)(frac * (double)(span - 8));
        sonic_x = clamp_int(sonic_x, start_x, end_x - 8);
        /* Piques arrieres <<<, tete (*-*), jambes en mouvement */
        mvwprintw(win, top_y,     sonic_x, (tick % 2 == 0) ? "<<<(*-*)" : "<< (*-*)" );
        mvwprintw(win, top_y + 1, sonic_x, "===/( )\\");
        mvwprintw(win, top_y + 2, sonic_x, (tick % 2 == 0) ? "<<< / \\ " : "<<  /\\  ");
    } else {
        sonic_x = end_x - 8 - (int)(frac * (double)(span - 8));
        sonic_x = clamp_int(sonic_x, start_x, end_x - 8);
        mvwprintw(win, top_y,     sonic_x, (tick % 2 == 0) ? "(*-*)>>>" : "(*-*) >>");
        mvwprintw(win, top_y + 1, sonic_x, "/( )\\===");
        mvwprintw(win, top_y + 2, sonic_x, (tick % 2 == 0) ? " / \\ >>>" : "  /\\  >>");
    }
    wattroff(win, COLOR_PAIR(PAIR_SONIC) | A_BOLD);

    wattron(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    for (i = 0; i < delivered; ++i) {
        int px = end_x - 2 - i * 3;
        if (px > start_x + 5) {
            mvwprintw(win, top_y + 2, px - 1, "[#]");
        }
    }
    wattroff(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
}

void render_transfer_animation(WINDOW *win, int top_y, int left_x, int width, const anim_state_t *state, int tick) {
    int max_y;
    int max_x;
    int start_x;
    int end_x;
    int row;
    anim_metrics_t metrics;
    double pct;
    int mode_pair;

    if (win == NULL || state == NULL || width < 28) {
        return;
    }

    getmaxyx(win, max_y, max_x);
    if (top_y < 0 || top_y + 5 >= max_y || left_x < 0 || left_x + width > max_x) {
        return;
    }

    metrics = compute_anim_metrics(state);
    pct = clamp_double(state->progress, 0.0, 1.0) * 100.0;
    start_x = left_x + 8;
    end_x = left_x + width - 8;
    mode_pair = (state->mode == ANIM_MODE_COMPRESSED) ? PAIR_SONIC : PAIR_MARIO;

    for (row = 0; row < 5; ++row) {
        mvwhline(win, top_y + row, left_x, ' ', width);
    }

    wattron(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    mvwprintw(win, top_y, left_x, "[A:SRC]");
    mvwprintw(win, top_y, end_x - 3, "[B:DST]");
    wattroff(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);

    wattron(win, COLOR_PAIR(mode_pair) | A_BOLD);
    mvwprintw(win, top_y + 4, left_x, "%s",
              (state->mode == ANIM_MODE_COMPRESSED) ? "SONIC (ZIP)" : "MARIO (BRUT)");
    wattroff(win, COLOR_PAIR(mode_pair) | A_BOLD);

    wattron(win, COLOR_PAIR(PAIR_INFO));
    mvwprintw(win, top_y + 4, left_x + 13, " | %.1f%% | %.1f KB/s | ETA: %.1fs | Colis: %d | A/R: %d",
              pct,
              state->throughput_bps / 1024.0,
              state->estimated_sec,
              metrics.package_count,
              metrics.round_trips);
    wattroff(win, COLOR_PAIR(PAIR_INFO));

    if (state->mode == ANIM_MODE_COMPRESSED) {
        draw_sonic_scene(win, top_y, start_x, end_x, state, metrics, tick);
    } else {
        draw_mario_scene(win, top_y, start_x, end_x, state, metrics, tick);
    }
}