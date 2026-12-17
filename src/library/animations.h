#ifndef ANIMATIONS_H
#define ANIMATIONS_H

#include <ncurses.h>
#include <stddef.h>

/**
 * @brief Mode d'animation associe au type de transfert.
 */
typedef enum {
    ANIM_MODE_RAW = 0,
    ANIM_MODE_COMPRESSED = 1
} anim_mode_t;

/**
 * @brief Etat courant d'un transfert pour piloter l'affichage anime.
 */
typedef struct {
    anim_mode_t mode;
    const char *label;
    double progress;
    double throughput_bps;
    double estimated_sec;
    size_t total_bytes;
    size_t sent_bytes;
} anim_state_t;

/**
 * @brief Parametres visuels calcules selon le debit et la duree estimee.
 */
typedef struct {
    int package_count;
    int round_trips;
    int frame_delay_ms;
    int anim_tick;
} anim_metrics_t;

/**
 * @brief Calcule le nombre de colis, d'allers-retours et le delai de trame.
 *
 * @param state Pointeur vers l'etat courant du transfert.
 * @return Metriques calculees pour l'animation.
 */
anim_metrics_t compute_anim_metrics(const anim_state_t *state);

/**
 * @brief Dessine la scene d'animation (Mario ou Sonic) dans une fenetre ncurses.
 *
 * @param win Fenetre ncurses cible.
 * @param top_y Ligne de depart de la zone d'animation.
 * @param left_x Colonne de depart de la zone d'animation.
 * @param width Largeur disponible dans la fenetre.
 * @param state Pointeur vers l'etat courant du transfert.
 * @param tick Compteur d'iteration de l'animation.
 */
void render_transfer_animation(WINDOW *win, int top_y, int left_x, int width, const anim_state_t *state, int tick);

#endif