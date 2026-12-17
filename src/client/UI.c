#include "ui.h"
#include "../library/handlers.h"
#include <stdio.h>
#include <string.h>

enum {
    PAIR_MARIO = 1,
    PAIR_SONIC = 2,
    PAIR_INFO  = 3,
    PAIR_BOX   = 4
};

int ui_init(ui_context_t *ctx) {
    if (ctx == NULL) {
        return -1;
    }

    ctx->main_win = initscr();
    if (ctx->main_win == NULL) {
        return -1;
    }

    ctx->tick = 0;
    cbreak();
    noecho();
    curs_set(0);
    nodelay(ctx->main_win, TRUE);
    keypad(ctx->main_win, TRUE);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(PAIR_MARIO, COLOR_RED, -1);
        init_pair(PAIR_SONIC, COLOR_CYAN, -1);
        init_pair(PAIR_INFO,  COLOR_YELLOW, -1);
        init_pair(PAIR_BOX,   COLOR_MAGENTA, -1);
    }

    return 0;
}

void ui_cleanup(ui_context_t *ctx) {
    if (ctx != NULL) {
        ctx->main_win = NULL;
    }
    if (!isendwin()) {
        endwin();
    }
}

void ui_render_transfer(ui_context_t *ctx, const anim_state_t *state) {
    int max_y;
    int max_x;
    const char *title;

    if (ctx == NULL || ctx->main_win == NULL || state == NULL) {
        return;
    }

    getmaxyx(ctx->main_win, max_y, max_x);
    werase(ctx->main_win);

    wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
    box(ctx->main_win, 0, 0);
    wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));

    title = (state->label != NULL && state->label[0] != '\0') ? state->label : "Transfert FTP";
    wattron(ctx->main_win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    mvwprintw(ctx->main_win, 1, 2, "Client FTP LP25 - %s", title);
    wattroff(ctx->main_win, COLOR_PAIR(PAIR_INFO) | A_BOLD);

    if (max_y >= 9 && max_x >= 32) {
        render_transfer_animation(ctx->main_win, 2, 2, max_x - 4, state, ctx->tick);
    } else {
        mvwprintw(ctx->main_win, 3, 2, "Fenêtre trop petite (%dx%d)", max_x, max_y);
    }

    wattron(ctx->main_win, COLOR_PAIR(PAIR_INFO));
    mvwprintw(ctx->main_win, max_y - 2, 2, "Octets: %zu / %zu", state->sent_bytes, state->total_bytes);
    wattroff(ctx->main_win, COLOR_PAIR(PAIR_INFO));

    wrefresh(ctx->main_win);
    ctx->tick++;
}

void ui_step_transfer(ui_context_t *ctx, const anim_state_t *state) {
    anim_metrics_t metrics;

    if (ctx == NULL || ctx->main_win == NULL || state == NULL) {
        return;
    }

    metrics = compute_anim_metrics(state);
    ui_render_transfer(ctx, state);
    napms(metrics.frame_delay_ms);
}

static void prompt_input(WINDOW *win, int y, int x, const char *label,
                         const char *default_val, char *out, size_t out_sz) {
    echo();
    curs_set(1);
    mvwprintw(win, y, x, "%s", label);
    wclrtoeol(win);
    box(win, 0, 0);
    wrefresh(win);

    if (wgetnstr(win, out, (int)out_sz - 1) == ERR || out[0] == '\0') {
        snprintf(out, out_sz, "%s", (default_val != NULL) ? default_val : "");
    }

    noecho();
    curs_set(0);
}

static void show_status_popup(WINDOW *win, const char *title, const char *msg) {
    int max_y;
    int max_x;
    getmaxyx(win, max_y, max_x);
    werase(win);
    wattron(win, COLOR_PAIR(PAIR_BOX));
    box(win, 0, 0);
    wattroff(win, COLOR_PAIR(PAIR_BOX));

    wattron(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
    mvwprintw(win, 2, 2, "%.*s", max_x - 4, title);
    wattroff(win, COLOR_PAIR(PAIR_INFO) | A_BOLD);

    mvwprintw(win, 4, 2, "%.*s", max_x - 4, msg);
    mvwprintw(win, max_y - 2, 2, "Appuie sur une touche pour revenir...");
    wrefresh(win);
    wgetch(win);
}

int ui_run_interactive_menu(ui_context_t *ctx, const client_options_t *opts, int sock_fd) {
    static const char *menu_items[] = {
        "Lister le contenu du serveur",
        "Definir source / destination locale",
        "Envoyer un element (brut - Mario)",
        "Envoyer un element (compresse - Sonic)",
        "Telecharger un element",
        "Supprimer un element",
        "Quitter"
    };
    const int item_count = (int)(sizeof(menu_items) / sizeof(menu_items[0]));
    char current_source[256];
    int selected = 0;
    int running = 1;
    int ch;
    int max_y;
    int max_x;
    int i;

    if (ctx == NULL || ctx->main_win == NULL || opts == NULL) {
        return -1;
    }

    snprintf(current_source, sizeof(current_source), "%s",
             (opts->source && opts->source[0] != '\0') ? opts->source : "");

    nodelay(ctx->main_win, FALSE);

    while (running) {
        getmaxyx(ctx->main_win, max_y, max_x);
        werase(ctx->main_win);

        wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
        box(ctx->main_win, 0, 0);
        wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));

        wattron(ctx->main_win, COLOR_PAIR(PAIR_INFO) | A_BOLD);
        mvwprintw(ctx->main_win, 1, 2, "FTP LP25 - Serveur: %s:%s",
                  opts->server ? opts->server : "?",
                  opts->port ? opts->port : CLIENT_DEFAULT_PORT);
        wattroff(ctx->main_win, COLOR_PAIR(PAIR_INFO) | A_BOLD);

        mvwprintw(ctx->main_win, 2, 2, "Source/Cible: %s",
                  current_source[0] != '\0' ? current_source : "(non definie)");

        wattron(ctx->main_win, COLOR_PAIR(PAIR_SONIC));
        mvwprintw(ctx->main_win, 3, 2, "Fleches Haut/Bas + Entree (ou 'q' pour quitter)");
        wattroff(ctx->main_win, COLOR_PAIR(PAIR_SONIC));

        for (i = 0; i < item_count && 5 + i < max_y - 1; ++i) {
            if (i == selected) {
                wattron(ctx->main_win, COLOR_PAIR(PAIR_MARIO) | A_BOLD | A_REVERSE);
            }
            mvwprintw(ctx->main_win, 5 + i, 4, "%.*s", max_x - 6, menu_items[i]);
            if (i == selected) {
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_MARIO) | A_BOLD | A_REVERSE);
            }
        }

        wrefresh(ctx->main_win);
        ch = wgetch(ctx->main_win);

        if (ch == KEY_UP) {
            selected = (selected - 1 + item_count) % item_count;
        } else if (ch == KEY_DOWN) {
            selected = (selected + 1) % item_count;
        } else if (ch == 'q' || ch == 'Q') {
            running = 0;
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            if (selected == item_count - 1) {
                running = 0;
            } else if (selected == 0) {
                char **entries = NULL;
                size_t count = 0;
                werase(ctx->main_win);
                wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                box(ctx->main_win, 0, 0);
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                mvwprintw(ctx->main_win, 2, 2, "Contenu du serveur:");
                if (ftp_client_list(sock_fd, &entries, &count) == 0) {
                    size_t k;
                    for (k = 0; k < count && 4 + (int)k < max_y - 2; ++k) {
                        mvwprintw(ctx->main_win, 4 + (int)k, 4, "- %.*s", max_x - 8, entries[k]);
                    }
                    if (count == 0) {
                        mvwprintw(ctx->main_win, 4, 4, "(dossier vide)");
                    }
                    ftp_client_free_list(entries, count);
                } else {
                    mvwprintw(ctx->main_win, 4, 4, "Erreur lors de la recuperation de la liste.");
                }
                mvwprintw(ctx->main_win, max_y - 2, 2, "Touche pour revenir...");
                wrefresh(ctx->main_win);
                wgetch(ctx->main_win);
            } else if (selected == 1) {
                werase(ctx->main_win);
                wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                box(ctx->main_win, 0, 0);
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                prompt_input(ctx->main_win, 3, 2, "Nouveau chemin source/cible: ",
                             current_source, current_source, sizeof(current_source));
            } else if (selected == 2 || selected == 3) {
                int comp = (selected == 3) ? 1 : 0;
                char path_buf[256];
                werase(ctx->main_win);
                wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                box(ctx->main_win, 0, 0);
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                prompt_input(ctx->main_win, 3, 2, "Fichier local a envoyer: ",
                             current_source, path_buf, sizeof(path_buf));
                if (ftp_client_upload(sock_fd, path_buf, comp, ctx,
                                      comp ? ANIM_MODE_COMPRESSED : ANIM_MODE_RAW) == 0) {
                    show_status_popup(ctx->main_win, "Transfert termine",
                                      "Fichier envoye avec succes !");
                } else {
                    show_status_popup(ctx->main_win, "Echec transfert",
                                      "Impossible d'envoyer le fichier (chemin invalide ou erreur reseau).");
                }
            } else if (selected == 4) {
                char remote_name[128];
                char dest_dir[256];
                werase(ctx->main_win);
                wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                box(ctx->main_win, 0, 0);
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                prompt_input(ctx->main_win, 3, 2, "Nom du fichier distant: ",
                             "", remote_name, sizeof(remote_name));
                prompt_input(ctx->main_win, 5, 2, "Dossier/fichier destination local: ",
                             current_source[0] != '\0' ? current_source : ".",
                             dest_dir, sizeof(dest_dir));
                if (ftp_client_download(sock_fd, remote_name, dest_dir, ctx) == 0) {
                    show_status_popup(ctx->main_win, "Telechargement termine",
                                      "Fichier recu avec succes !");
                } else {
                    show_status_popup(ctx->main_win, "Echec telechargement",
                                      "Fichier introuvable sur le serveur ou erreur.");
                }
            } else if (selected == 5) {
                char target[128];
                werase(ctx->main_win);
                wattron(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                box(ctx->main_win, 0, 0);
                wattroff(ctx->main_win, COLOR_PAIR(PAIR_BOX));
                prompt_input(ctx->main_win, 3, 2, "Nom du fichier a supprimer sur le serveur: ",
                             "", target, sizeof(target));
                if (ftp_client_remove(sock_fd, target) == 0) {
                    show_status_popup(ctx->main_win, "Suppression OK",
                                      "Fichier supprime sur le serveur.");
                } else {
                    show_status_popup(ctx->main_win, "Echec suppression",
                                      "Impossible de supprimer ce fichier.");
                }
            }
        }
    }

    return 0;
}