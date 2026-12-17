#ifndef UI_H
#define UI_H

#include "animations.h"
#include "client.h"
#include <ncurses.h>
#include <stddef.h>

/**
 * @brief Contexte d'affichage ncurses pour les transferts et le menu interactif.
 */
typedef struct {
    WINDOW *main_win;
    int tick;
} ui_context_t;

/**
 * @brief Initialise l'environnement ncurses et le contexte UI.
 *
 * @param ctx Contexte UI a initialiser.
 * @return 0 en cas de succes, -1 en cas d'erreur.
 */
int ui_init(ui_context_t *ctx);

/**
 * @brief Ferme proprement l'environnement ncurses.
 *
 * @param ctx Contexte UI a nettoyer.
 */
void ui_cleanup(ui_context_t *ctx);

/**
 * @brief Affiche ou met a jour la vue de transfert avec animation.
 *
 * @param ctx Contexte UI actif.
 * @param state Etat courant du transfert.
 */
void ui_render_transfer(ui_context_t *ctx, const anim_state_t *state);

/**
 * @brief Lance l'ecran / menu interactif ncurses apres authentification.
 *
 * @param ctx Contexte UI actif.
 * @param opts Options client (serveur, source, etc.).
 * @return 0 si tout s'est bien passe, -1 sinon.
 */
int ui_run_interactive_menu(ui_context_t *ctx, const client_options_t *opts, int sock_fd);

void ui_step_transfer(ui_context_t *ctx, const anim_state_t *state);

#endif