// Star Fox Extras : greffon de SpaceAnimalsRecomp (page « Options » du mod, F1 > Mods, ou l'écran de démarrage).
//
//   - marqueur de coup au but : dessin sur le réticule, son et secousse de la manette ; un autre pour un ennemi abattu ;
//   - tir rapide sur un bouton au choix ;
//   - propulsion, frein, demi-tour et looping sur le stick droit ;
//   - courbe du stick gauche ;
//   - verrouillage d'une cible ou d'une partie d'un boss, que le vaisseau et les tirs suivent (combat.h, cibles.h, visee.h) ;
//   - ralenti ; parfois, un film de l'ennemi abattu au ralenti (film.h, prises.h) ;
//   - parties à casser : les ailes et les réacteurs de Star Wolf (casse.h) ; un chasseur touché à l'aile part en vrille (vrille.h) ;
//   - vue intérieure de l'Arwing : ses écrans montrent de vraies valeurs, un viseur montre la cible (cockpit.h, tableau.h) ;
//   - icônes des boutons d'après la manette : PlayStation, Xbox ou Switch (icones.h) ;
//   - chronomètre de mission, cinématiques sans bandes noires, menu des développeurs.
//
//   gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -I recomp/runtime
//       -o starfox-extras.dll tools/plugin/starfox-extras/starfox_extras.c      (Linux : -fPIC, -lm, libstarfox-extras.so)
// à placer dans mods/starfox-extras/plugin/, avec mod.json et hooks.txt dans mods/starfox-extras/ (voir README.md).
//
// Tout ce qui touche au jeu passe par des gestionnaires de ses scripts, appelés par pointeur : aucune reconstruction, sauf pour
// les effets au ralenti (sur_effets, hooks.txt), qui s'en passent sinon. Les adresses sont celles du build a7730d0f (mise à jour 1.2.0 du jeu, « 2.0.0 » pour l'API) ;
// le début de chaque fonction est comparé avant tout remplacement, et un écart retire la seule option concernée.
//
// RECOMP_EXTRAS_LOG=1 : réticule, coups au but, ennemis abattus, cibles, tirs et ralenti dans le journal (essais).
// RECOMP_EXTRAS_COCKPIT=n : ce que la vue intérieure laisse de côté (essais ; 1 les panneaux du jeu, 2 ses écrans, 4 sa caméra).
// RECOMP_EXTRAS_FILM=n : ce que le film laisse de côté (essais ; voir SANS_ARRET et la suite, dans film.h).
// RECOMP_EXTRAS_PLAYER=1 : le stick gauche est poussé vers la cible verrouillée, comme par un joueur (essais sans personne).
// RECOMP_EXTRAS_DELAY=ms : le retard de l'image sur le jeu, pour poser les marques (essais ; 16 sinon).
// RECOMP_EXTRAS_WINGS=all : l'aile perdue est cachée sur tout chasseur qui a un modèle animé près de lui (essais ; voir vrille.h).
#include "icones.h"
#include "plugin/sar_hud.h"
#include "plugin/sar_ui.h"
#include "sons.h"
#include "visee.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const SarPluginApi *api;   // NULL dans le launcher
static const SarHudApi *hud;      // NULL sur un runtime sans l'extension « hud »
static const SarUiApi *ui;
static int g_trace, g_joueur;

// ------------------------------------------------------------------------------------------------------------ réglages

enum {
    R_MARQUEUR, R_STYLE, R_TAILLE, R_ABATTU, R_SON, R_VOLUME, R_SECOUSSE,   // coups au but
    R_TIR, R_CADENCE, R_STICK_DROIT, R_COURBE,                         // commandes
    R_ICONES,                                                          // icônes des boutons
    R_CHRONO, R_BANDES, R_DEV,                                         // jeu
    R_VERROU, R_BOUTON_VERROU, R_SUIVI, R_FLECHIR, R_PORTEE, R_PARTIES,  // visée
    R_RALENTI, R_BOUTON_RALENTI, R_VITESSE, R_DUREE, R_RECHARGE,       // ralenti
    R_COCKPIT, R_HAUSSE, R_EPURE, R_VISEUR, R_INTERIEUR,               // vue intérieure
    R_CASSE, R_AILE, R_MOTEUR, R_VIRAGE,                               // parties à casser
    R_VRILLE, R_VRILLE_AILE, R_VRILLE_OS,                              // vrille : un chasseur touché à l'aile
    R_FILM, R_FILM_STYLE, R_FILM_LONG, R_FILM_FLOU,                    // film d'un ennemi abattu
    R_NB
};
static const struct { const char *cle; int defaut, max; } kReglages[R_NB] = {
    [R_MARQUEUR] = {"hit_marker", 1, 1},       [R_STYLE] = {"marker_style", 0, 2},
    [R_TAILLE] = {"marker_size", 1, 2},        [R_ABATTU] = {"kill_marker", 1, 1},
    [R_SON] = {"hit_sound", 0, SONS_STYLES - 1},
    [R_VOLUME] = {"sound_volume", 60, 100},    [R_SECOUSSE] = {"controller_kick", 2, 3},
    [R_TIR] = {"rapid_fire", 1, 7},            [R_CADENCE] = {"rapid_fire_rate", 2, 2},
    [R_STICK_DROIT] = {"right_stick_moves", 1, 1}, [R_COURBE] = {"left_stick_curve", 0, 3},
    [R_ICONES] = {"button_icons", 0, 4},
    [R_CHRONO] = {"mission_timer", 0, 1},      [R_BANDES] = {"cutscene_bars", 1, 1},
    [R_DEV] = {"developer_menu", 0, 1},
    [R_VERROU] = {"target_lock", 0, 3},        [R_BOUTON_VERROU] = {"target_lock_button", 0, 4},
    [R_SUIVI] = {"steering_help", 60, 100},    [R_FLECHIR] = {"shot_bending", 10, 20},
    [R_PORTEE] = {"lock_range", 100, 150},     [R_PARTIES] = {"enemy_parts", 1, 1},
    [R_RALENTI] = {"slow_motion", 0, 2},       [R_BOUTON_RALENTI] = {"slow_motion_button", 0, 4},
    [R_VITESSE] = {"slow_motion_speed", 45, 80}, [R_DUREE] = {"slow_motion_length", 2, 6},
    [R_RECHARGE] = {"slow_motion_refill", 1, 2},
    [R_COCKPIT] = {"cockpit_screens", 0, 1},   [R_HAUSSE] = {"cockpit_height", 1, 2},
    [R_EPURE] = {"cockpit_clean", 0, 1},       [R_VISEUR] = {"cockpit_targeting", 0, 1},
    [R_INTERIEUR] = {"cockpit_interior", 0, 1},
    [R_CASSE] = {"breakable_parts", 0, 2},     [R_AILE] = {"wing_hits", 3, 8},
    [R_MOTEUR] = {"engine_damage", 150, 400},  [R_VIRAGE] = {"wing_turn_loss", 40, 80},
    [R_VRILLE] = {"fighter_spinouts", 0, 2},   [R_VRILLE_AILE] = {"fighter_wing_size", 50, 90},
    [R_VRILLE_OS] = {"fighter_wings_off", 0, 1},
    [R_FILM] = {"kill_cam", 0, 3},             [R_FILM_STYLE] = {"kill_cam_style", 0, 2},
    [R_FILM_LONG] = {"kill_cam_length", 1, 2}, [R_FILM_FLOU] = {"kill_cam_blur", 1, 1},
};
static atomic_int g_reglage[R_NB];

static int reglage(int r) { return atomic_load_explicit(&g_reglage[r], memory_order_relaxed); }

static void lire_reglages(int (*lire)(void *ctx, const char *cle, char *out, size_t cap), void *ctx) {
    for (int r = 0; r < R_NB; r++) {
        char v[16];
        int n = kReglages[r].defaut;
        if (lire(ctx, kReglages[r].cle, v, sizeof v)) {
            char *fin;
            const long l = strtol(v, &fin, 10);
            if (fin != v && l >= 0 && l <= kReglages[r].max) n = (int)l;
        }
        atomic_store(&g_reglage[r], n);
    }
}
static int lire_du_jeu(void *ctx, const char *cle, char *out, size_t cap) { (void)ctx; return api->setting_get(cle, out, cap); }

static void changer(int r, int valeur) {
    atomic_store(&g_reglage[r], valeur);
    char v[16];
    snprintf(v, sizeof v, "%d", valeur);
    ui->setting_set(ui->ctx, kReglages[r].cle, v);
    if (r == R_BANDES && hud) hud->cutscene_bars(valeur);
}

// ----------------------------------------------------------------------------------------------------------- l'horloge

static uint64_t maintenant_ns(void) {
    uint64_t ns = 0;
    api->game_clock(NULL, &ns);
    return ns;
}
static uint64_t maintenant_ms(void) { return maintenant_ns() / 1000000u; }

// --------------------------------------------------------------------------------------------------- dessin du marqueur

enum { M_COUP, M_ABATTU };
enum { S_AILES, S_VERROU, S_CROIX };
#define DUREE_COUP 200.0f
#define DUREE_ABATTU 420.0f

// où vont les formes : l'écran du jeu (SarHudCanvas) ou l'aperçu de la page d'options (triangles de SarUiCanvas)
typedef struct Toile {
    void (*convexe)(struct Toile *t, const float *xy, int n, uint32_t col);
    const void *cible;
} Toile;

static uint32_t couleur(uint32_t bbggrr, float alpha) {
    const float a = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    return (uint32_t)(a * 255.0f + 0.5f) << 24 | bbggrr;
}
static uint32_t melange(uint32_t a, uint32_t b, float k) {
    uint32_t r = 0;
    for (int d = 0; d < 24; d += 8) {
        const float x = (float)(a >> d & 255), y = (float)(b >> d & 255);
        r |= (uint32_t)(x + (y - x) * k + 0.5f) << d;
    }
    return r;
}

// un quadrilatère donné dans le repère d'une diagonale : u le long de la diagonale, v en travers
static void lame(Toile *t, float x, float y, float cu, float su, const float uv[8], uint32_t col) {
    float p[8];
    for (int i = 0; i < 4; i++) {
        p[2 * i] = x + uv[2 * i] * cu - uv[2 * i + 1] * su;
        p[2 * i + 1] = y + uv[2 * i] * su + uv[2 * i + 1] * cu;
    }
    t->convexe(t, p, 4, col);
}

// Un trait épais de (x0, y0) à (x1, y1)
static void trait(Toile *t, float x0, float y0, float x1, float y1, float ep, uint32_t col) {
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.01f) return;
    const float nx = -dy / l * ep * 0.5f, ny = dx / l * ep * 0.5f;
    const float p[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    t->convexe(t, p, 4, col);
}

// Le marqueur, âgé de `ms`, centré sur (x, y) ; u : pixels par unité d'une image de 1080 lignes. Rend 0 une fois fini.
static int marqueur(Toile *t, int genre, int style, int taille, float ms, float x, float y, float u) {
    static const float kTailles[] = {0.75f, 1.0f, 1.35f};
    const float duree = genre == M_ABATTU ? DUREE_ABATTU : DUREE_COUP;
    if (ms < 0 || ms >= duree) return 0;
    const float k = ms / duree;
    // ouverture : les lames partent serrées, dépassent un peu leur place et y reviennent
    const float o = ms < 50 ? ms / 50 * 1.15f : ms < 90 ? 1.15f - (ms - 50) / 40 * 0.15f : 1.0f;
    const float alpha = k < 0.45f ? 1.0f : 1.0f - (k - 0.45f) / 0.55f;
    u *= kTailles[taille < 0 || taille > 2 ? 1 : taille] * (genre == M_ABATTU ? 1.3f : 1.0f);
    // vert des lasers de l'Arwing, ou jaune pour les équerres (le réticule du jeu est fait des mêmes, en vert) ; orange
    // pour un ennemi abattu ; blanc à l'instant du coup
    const uint32_t vif = genre == M_ABATTU ? 0x2A5AFFu : style == S_VERROU ? 0x3CE6FFu : 0x7CFF4Au;
    const uint32_t ton = melange(0xFFFFFFu, vif, ms < 30 ? 0.15f : ms < 110 ? 0.15f + (ms - 30) / 80 * 0.85f : 1.0f);
    const uint32_t col = couleur(ton, alpha), ombre = couleur(0x000000u, alpha * 0.45f);
    const float r0 = (13.0f + 9.0f * o) * u;

    if (style == S_VERROU) {   // quatre équerres, comme le verrouillage d'une cible
        const float c = r0 * 1.05f, b = 11.0f * u;
        for (int passe = 0; passe < 2; passe++) {
            const float ep = (passe ? 3.0f : 5.5f) * u;
            const uint32_t q = passe ? col : ombre;
            for (int i = 0; i < 4; i++) {
                const float sx = i & 1 ? 1.0f : -1.0f, sy = i & 2 ? 1.0f : -1.0f;
                trait(t, x + sx * (c + ep * 0.5f), y + sy * c, x + sx * (c - b), y + sy * c, ep, q);
                trait(t, x + sx * c, y + sy * (c - ep * 0.5f), x + sx * c, y + sy * (c - b), ep, q);
            }
        }
    } else {
        for (int passe = 0; passe < 2; passe++) {
            const float g = passe ? 0 : 1.6f * u;   // l'ombre déborde de la lame
            const uint32_t q = passe ? col : ombre;
            for (int i = 0; i < 4; i++) {
                const float cu = i & 1 ? 0.70710678f : -0.70710678f, su = i & 2 ? 0.70710678f : -0.70710678f;
                if (style == S_CROIX) {
                    const float l = 15.0f * u, e = 1.7f * u;
                    const float uv[8] = {r0 - g, -e - g, r0 + l + g, -e - g, r0 + l + g, e + g, r0 - g, e + g};
                    lame(t, x, y, cu, su, uv, q);
                } else {
                    // une aile d'Arwing : pointe effilée vers le réticule, bout large et coupé en biais vers le haut
                    const float l = 21.0f * u, e = 3.4f * u;
                    const float s = (i == 0 || i == 3) ? 1.0f : -1.0f;   // le biais, symétrique gauche-droite
                    const float uv[8] = {r0 - 3 * g, 0, r0 + l * 0.72f, -s * (e + g), r0 + l + 2 * g, -s * e * 0.2f,
                                         r0 + l * 0.80f, s * (e * 0.55f + g)};
                    lame(t, x, y, cu, su, uv, q);
                }
            }
        }
    }
    if (genre == M_ABATTU) {   // un losange de verrouillage qui s'élargit et s'efface
        const float e = 1.0f - (1.0f - k) * (1.0f - k), r = (26.0f + 34.0f * e) * u, ep = (4.0f - 2.8f * e) * u;
        const uint32_t q = couleur(ton, (1.0f - k) * 0.9f);
        trait(t, x, y - r, x + r, y, ep, q);
        trait(t, x + r, y, x, y + r, ep, q);
        trait(t, x, y + r, x - r, y, ep, q);
        trait(t, x - r, y, x, y - r, ep, q);
    }
    return 1;
}

// ------------------------------------------------------------------------------------------------------ dans la partie

static _Atomic uint64_t g_pilote_ms;               // la dernière étape du jeu où le joueur pilotait
static atomic_int g_pilote;                        // pilotait-il à la dernière ?
static _Atomic uint64_t g_autre_ms;                // la dernière étape où quelqu'un d'une autre machine pilotait aussi
static atomic_int g_facteur = 1000;                // la vitesse du jeu en millièmes (ralenti)
static _Atomic uint64_t g_app;                     // l'objet du moteur où la régler
static atomic_int g_ralenti_appuis, g_ralenti_tenu;   // le bouton du ralenti : appuis comptés ; tenu
static atomic_int g_touches, g_abattus;            // coups au but et ennemis abattus : ils remplissent la réserve du ralenti
static _Atomic uint64_t g_coup_ms, g_abattu_ms;   // le dernier coup au but, le dernier ennemi abattu
static _Atomic uint64_t g_son_ms;                  // le dernier son d'un coup au but
static int g_son_coup[SONS_STYLES][3], g_son_abattu[SONS_STYLES];

// L'âge en ms d'un instant noté par un autre fil (qui peut l'avoir noté juste après `t` : négatif) ; 0 : jamais noté.
static int64_t age(uint64_t t, _Atomic uint64_t *quand) {
    const uint64_t q = atomic_load(quand);
    return q ? (int64_t)(t - q) : INT64_MAX;
}
static int en_vol(uint64_t t) { return age(t, &g_pilote_ms) < 250; }   // ni menu, ni pause, ni cinématique
// Une partie en ligne : ni ralenti, chaque machine y tient la même cadence, ni visée.
static int a_plusieurs(uint64_t t) { return age(t, &g_autre_ms) < 10000; }

static void signaler(int genre) {
    const uint64_t t = maintenant_ms();
    if (g_trace) api->log("%s at %llu ms", genre == M_ABATTU ? "kill" : "hit", (unsigned long long)t);
    atomic_fetch_add(genre == M_ABATTU ? &g_abattus : &g_touches, 1);
    if (!hud) return;
    if (genre == M_ABATTU && !reglage(R_ABATTU)) return;   // le coup qui l'a abattu a déjà son marqueur
    atomic_store(genre == M_ABATTU ? &g_abattu_ms : &g_coup_ms, t ? t : 1);
    if (reglage(genre == M_ABATTU ? R_ABATTU : R_MARQUEUR)) hud->show((int)DUREE_ABATTU + 60);
    const float force[] = {0, 0.45f, 0.75f, 1.0f}, f = force[reglage(R_SECOUSSE)];
    if (f > 0) {
        if (genre == M_ABATTU) hud->rumble(0.75f * f, 0.65f * f, 130);
        else hud->rumble(0.25f * f, 0.60f * f, 60);
    }
    // les coups d'une même salve tombent ensemble : un seul son par 45 ms
    const float vol = (float)reglage(R_VOLUME) / 100.0f;
    uint64_t dernier = atomic_load(&g_son_ms);
    if (vol > 0 && (genre == M_ABATTU || ((int64_t)(t - dernier) >= 45 && atomic_compare_exchange_strong(&g_son_ms, &dernier, t)))) {
        static atomic_uint tour;
        const int k = reglage(R_SON), son = genre == M_ABATTU ? g_son_abattu[k] : g_son_coup[k][atomic_fetch_add(&tour, 1) % 3];
        if (son) hud->sound_play(son, vol * vol, 0);
    }
}

static void convexe_hud(Toile *t, const float *xy, int n, uint32_t col) {
    const SarHudCanvas *c = t->cible;
    c->fill(c, xy, n, col);
}

// ------------------------------------------------------------------------------------- les scripts du jeu (adresses)

// (décalages dans main ; les quatre premiers mots de chaque fonction, vérifiés avant tout remplacement)
enum {
    F_COUP, F_RETICULE, F_TOUCHES, F_DEV_1, F_DEV_2,                               // gestionnaires remplacés
    F_POSITION, F_JOUEUR, F_PROPRIETAIRE, F_LOCAL, F_TEMPS, F_ECRAN,               // fonctions du moteur appelées
    F_PROPRIETE, F_COMPOSANT, F_ENTITE, F_NB_APPELS,
    F_GLYPHE = F_NB_APPELS,                                                        // code lu, dont dépendent des décalages
    F_ROTATION, F_ECHELLE, F_REQUETE, F_ECRIRE,                                    // visée : fonctions du moteur appelées
    F_VOL_ARWING, F_VOL_LANDMASTER, F_VOL_SOUSMARIN, F_TOURELLE,                   // visée : gestionnaires remplacés
    F_LASER, F_LASER_LANDMASTER, F_TIR_CHARGE, F_BOMBE, F_FIN_VISEE,
    F_RAYON = F_FIN_VISEE, F_RAYON_OU, F_RAYON_QUI, F_PHYSIQUE, F_FIN_VUE,                      // une cible est-elle en vue ? (facultatif)
    F_VARIABLE = F_FIN_VUE, F_EFFETS,                                            // ralenti
    F_CAMERA, F_MODELES, F_LAMPES, F_CORPS,                                      // cockpit : gestionnaires remplacés
    F_LUMIERE, F_SANS_LUMIERE, F_LUMIERE_CORPS, F_SANS_LUMIERE_CORPS, F_EVENEMENT,   // cockpit : fonctions des scripts, puis du moteur, appelées
    F_LOUP, F_FUMEE,                                                             // casse : gestionnaire remplacé, fonction d'un script appelée
    F_VUE, F_PROJECTION,                                                         // film : fonctions du moteur appelées
    F_PROJECTILE, F_TOURNER,                                                     // film : gestionnaire remplacé, fonction du moteur appelée (facultatif)
    F_CMD_DEBUT, F_CMD_OEIL, F_CMD_NET, F_CMD_ELAN, F_CMD_FIN,                   // film : les effets sur l'image (facultatif)
    F_IMPACT_MOTIF, F_IMPACT_BASE, F_OS, F_NB                                    // vrille : gestionnaires remplacés, fonction du moteur appelée (facultatif)
};
static const struct { uint32_t adresse, debut[4]; } kFonctions[F_NB] = {
    [F_COUP] = {0x91f790, {0xd503237f, 0xd10303ff, 0xa90a7bfd, 0xa90b4ff4}},       // global_mission_state, « shot_hit »
    [F_RETICULE] = {0x99e8cb0, {0xd503237f, 0xa9ba7bfd, 0xa9016ffc, 0xa90267fa}},  // target_reticle, chaque image
    [F_TOUCHES] = {0xa59dc90, {0xd503237f, 0xd10483ff, 0xa90f7bfd, 0xa91057fc}},   // hud_root_trigger_hits, chaque image
    [F_DEV_1] = {0xaaec620, {0xd503237f, 0xd10103ff, 0xa9027bfd, 0xa9034ff4}},     // conditions du menu Eclipse Debug
    [F_DEV_2] = {0xaaec800, {0xd503237f, 0xa9be7bfd, 0xf9000bf3, 0x910003fd}},
    [F_POSITION] = {0xb4dfe80, {0xd503237f, 0xd101c3ff, 0xa9017bfd, 0xf90013fb}},  // entity.get_world_position
    [F_JOUEUR] = {0xb535300, {0xf9401409, 0x394d612a, 0x7100055f, 0x540000e1}},    // user.get_primary
    [F_PROPRIETAIRE] = {0xb4e3bd0, {0xd503237f, 0xa9be7bfd, 0xa9014ff4, 0x910003fd}}, // entity.get_owning_user
    [F_LOCAL] = {0xb535520, {0xd503237f, 0xd10103ff, 0xa9027bfd, 0xf9001bf3}},     // user.is_local
    [F_TEMPS] = {0xb52e200, {0xf9401809, 0xb4000109, 0x5283640a, 0x386a692a}},     // time.get_gameplay_delta
    [F_ECRAN] = {0xb4d7000, {0xd503237f, 0xd10203ff, 0xa9037bfd, 0xa90467fa}},     // draw.world_point_to_screen
    [F_PROPRIETE] = {0xb7373c0, {0xd503237f, 0xd10203ff, 0xa9047bfd, 0xa9055ff8}}, // propriété d'un composant
    [F_COMPOSANT] = {0xb700350, {0xd503237f, 0xd10203ff, 0xa9037bfd, 0xa90467fa}}, // référence -> composant
    [F_ENTITE] = {0xb6ffce0, {0xd503237f, 0xd10203ff, 0xa9037bfd, 0xa90467fa}},    // référence -> entité
    [F_GLYPHE] = {0xb7bdfe0, {0xd503237f, 0xd101c3ff, 0xa9037bfd, 0xf90023f7}},    // nom d'un bouton -> son caractère
    [F_ROTATION] = {0xb4e07c0, {0xd503237f, 0xd101c3ff, 0xa9017bfd, 0xf90013fb}},  // entity.get_world_rotation_quaternion
    [F_ECHELLE] = {0xb4e03e0, {0xd503237f, 0xd101c3ff, 0xa9017bfd, 0xf90013fb}},   // entity.get_world_scale
    [F_REQUETE] = {0xb71d400, {0xd503237f, 0xd10303ff, 0xa9087bfd, 0xf9004bf7}},   // tous les composants d'un type
    [F_ECRIRE] = {0xb737810, {0xd503237f, 0xd101c3ff, 0xa9037bfd, 0xf90023f7}},    // propriété d'un composant, en écriture
    [F_VOL_ARWING] = {0x8fa0fd0, {0xd503237f, 0xd10143ff, 0xa9037bfd, 0xa9044ff4}},     // late_tick de chaque véhicule
    [F_VOL_LANDMASTER] = {0x9c39e80, {0xd503237f, 0xd10143ff, 0xa9037bfd, 0xa9044ff4}},
    [F_VOL_SOUSMARIN] = {0x9514780, {0xd503237f, 0xd10143ff, 0xa9037bfd, 0xa9044ff4}},
    [F_TOURELLE] = {0x9b9bb70, {0xd503237f, 0xa9bb7bfd, 0xf9000bfc, 0xa9025ff8}},  // landmaster_anim_controller, tick
    [F_LASER] = {0x9b21e80, {0xd503237f, 0x6db63bef, 0x6d0133ed, 0x6d022beb}},     // « _fire_weapon » : Arwing, sous-marin
    [F_LASER_LANDMASTER] = {0x986c2c0, {0xd503237f, 0x6db63bef, 0x6d0133ed, 0x6d022beb}},
    [F_TIR_CHARGE] = {0x97e3c20, {0xd503237f, 0x6db63bef, 0x6d0133ed, 0x6d022beb}},
    [F_BOMBE] = {0x99902a0, {0xd503237f, 0x6db63bef, 0x6d0133ed, 0x6d022beb}},
    [F_RAYON] = {0xb51a160, {0xd503237f, 0xd10203ff, 0xa9037bfd, 0xf90023f9}},     // physics.raycast
    [F_RAYON_OU] = {0xb51cd10, {0x2f00e400, 0x2f00e401, 0xb4000301, 0x39404029}},  // physics.get_raycast_info_contact_position
    [F_RAYON_QUI] = {0xb51cc00, {0xb4000301, 0x39404029, 0x7100453f, 0x540002a1}}, // le composant touché
    [F_PHYSIQUE] = {0xb514d80, {0xf9401808, 0x529e9f09, 0x52800022, 0x72a00589}},  // physics.wait
    [F_VARIABLE] = {0xb6ad600, {0xd503237f, 0xd10103ff, 0xfd000be8, 0xa9027bfd}},  // donne une valeur à une variable du moteur
    [F_EFFETS] = {0xb9b8bc0, {0xd503237f, 0xd10303ff, 0xfd002bea, 0x6d0623e9}},    // les effets avancent (s0 : secondes)
    [F_CAMERA] = {0xaee8b50, {0xd503237f, 0x6db73bef, 0x6d0133ed, 0x6d022beb}},    // local_projection_camera, draw
    [F_MODELES] = {0x91f3f80, {0xd503237f, 0xfc170fec, 0x6d012beb, 0x6d0223e9}},   // arwing_reflect_cockpit, late_tick
    [F_LAMPES] = {0x948c420, {0xd503237f, 0xa9ba7bfd, 0xa9016ffc, 0xa90267fa}},    // arwing_relative_cockpit, tick
    [F_CORPS] = {0x9182360, {0xd503237f, 0xd10703ff, 0xfd00abea, 0x6d15a3e9}},     // arwing_model, late_tick
    [F_LUMIERE] = {0x948fdd0, {0xd503237f, 0xd10383ff, 0xa90b7bfd, 0xa90c57f6}},   // set_material_uniform_override_on_slot
    [F_SANS_LUMIERE] = {0x948fef0, {0xd503237f, 0xa9be7bfd, 0xf9000bf3, 0x910003fd}},    // clear_material_uniform_overrides
    [F_LUMIERE_CORPS] = {0x9183f40, {0xd503237f, 0xd10383ff, 0xa90b7bfd, 0xa90c57f6}},
    [F_SANS_LUMIERE_CORPS] = {0x9184060, {0xd503237f, 0xa9be7bfd, 0xf9000bf3, 0x910003fd}},
    [F_EVENEMENT] = {0xb72fbc0, {0xd503237f, 0xd10183ff, 0xa9037bfd, 0xa90457f6}},  // component.queue_event
    [F_LOUP] = {0x2bb03c0, {0xd503237f, 0x6db92beb, 0x6d0123e9, 0xa9027bfd}},      // wolf, tick
    [F_FUMEE] = {0x2ba1820, {0xd503237f, 0xa9bc7bfd, 0xf9000bfc, 0xa90257f6}},     // wolf, begin_smoke_trail
    [F_VUE] = {0xb4b5060, {0xd503237f, 0x6db733ed, 0x6d012beb, 0x6d0223e9}},       // camera.update_view
    [F_PROJECTION] = {0xb4b4480, {0xd503237f, 0x6db733ed, 0x6d012beb, 0x6d0223e9}},   // camera.update_projection
    [F_PROJECTILE] = {0x9898340, {0xd503237f, 0xd101c3ff, 0xa9057bfd, 0xa9064ff4}},   // laser_projectile, tick
    [F_TOURNER] = {0xb4e1480, {0xd503237f, 0xd10283ff, 0x6d062beb, 0x6d0723e9}},   // entity.set_world_rotation_quaternion
    [F_CMD_DEBUT] = {0xb4bdc80, {0xd503237f, 0xa9bc7bfd, 0xa9015ff8, 0xa90257f6}}, // draw.cmdlist_begin
    [F_CMD_OEIL] = {0xb4bf110, {0xf9401808, 0x52818f49, 0x72a010c9, 0xf94d7908}},  // draw.drawcall3d_camera_mask
    [F_CMD_NET] = {0xb4d4a90, {0xd503237f, 0xd10303ff, 0xfd0033ea, 0x6d06a3e9}},   // draw.postprocessing_dof
    [F_CMD_ELAN] = {0xb4d2440, {0xd503237f, 0xd102c3ff, 0x6d052beb, 0x6d0623e9}},  // draw.postprocessing_radial_blur
    [F_CMD_FIN] = {0xb4bddd0, {0xb40006a1, 0xd503237f, 0xa9be7bfd, 0xa9014ff4}},   // draw.cmdlist_end
    [F_IMPACT_MOTIF] = {0x56eab70, {0xd503237f, 0xd10703ff, 0x6d1433ed, 0x6d152beb}},   // enemy_small_patterned, « apply_projectile_damage »
    [F_IMPACT_BASE] = {0x53dd290, {0xd503237f, 0xd10503ff, 0x6d0c33ed, 0x6d0d2beb}},    // enemy_base, le même : wolf, kt_enemy, et d'autres
    [F_OS] = {0xb4a08b0, {0xd503237f, 0xfc170fec, 0x6d012beb, 0x6d0223e9}},        // animation.set_bone_transform
};
// Les propriétés lues : leur nom dans main, et la clé que le compilateur du jeu y associe
enum { P_ENNEMIS, P_VAISSEAU, P_MOUVEMENT, P_CAMERA, P_CIBLE, P_STICK, P_STICK_AJUSTE, P_VISIBLE, P_PIVOT, P_A_PIVOT, P_NIVEAU, P_OEIL, P_OEIL_Q,
       P_VIE, P_ETAT, P_TEMPS1, P_FIGURE, P_FAISCEAU, P_VIRAGE, P_SUIT, P_MINUTERIE, P_POSITION, P_INTOUCHABLE, P_RETICULE_VU,
       P_TEMPS0, P_CHUTE, P_SENS_CHUTE };
static const struct { uint32_t nom, cle; } kProprietes[] = {
    [P_ENNEMIS] = {0xc0520d7, 0x20340d},      // enemies_killed (entier)
    [P_VAISSEAU] = {0xc1e665e, 0x240680b},    // vehicle_state (composant)
    [P_MOUVEMENT] = {0xc0ad21e, 0x200000},    // movement_state (entier ; 3 : le joueur vole)
    [P_CAMERA] = {0xc15d2d7, 0x60a735},       // forced_cam_state (booléen)
    // écrites (combat.h) :
    [P_CIBLE] = {0xc0ade82, 0x240a80f},       // DBG_target (composant)
    [P_STICK] = {0xc1927a4, 0xa0e036},        // move_input (vec2, -1 à 1)
    [P_STICK_AJUSTE] = {0xc0dd18b, 0xa0e837}, // move_input_adjusted (vec2, -60 à 60)
    // d'un modèle (cockpit.h) :
    [P_VISIBLE] = {0xc121516, 0x601c07},      // visible (booléen)
    [P_PIVOT] = {0xc105c82, 0xc0a016},        // pivot_position (vec3)
    [P_A_PIVOT] = {0xc121516, 0x602510},      // has_pivot_transform (booléen ; ce nom n'est pas dans main, et il ne sert qu'aux erreurs)
    [P_NIVEAU] = {0xc0f6b61, 0x201004},       // force_lod_level (entier ; -1 : le jeu choisit)
    // de la caméra de l'Arwing (cockpit.h) ; leurs noms non plus :
    [P_OEIL] = {0xc121516, 0xc07010},         // le vaisseau dans le décor, d'où elle se place (vec3, +0xa8) : l'œil du pilote est à (-45.5, 0, 10) de là
    [P_OEIL_Q] = {0xc121516, 0xe15426},       // sa rotation (vec4, +0x18c)
    // des vaisseaux de Star Wolf (casse.h) ; des noms qui, eux non plus, ne servent qu'aux erreurs :
    [P_VIE] = {0xc121516, 0x231056},          // life (entier, +0x348)
    [P_ETAT] = {0xc121516, 0x202409},         // state (entier, +0x5c)
    [P_TEMPS1] = {0xc121516, 0x22f44f},       // time1 (entier, +0x32c)
    [P_FIGURE] = {0xc121516, 0x24c0b8},       // perform_special_movement (entier, +0x4f8 ; 7 looping, 8 demi-tour, 10 tonneau)
    [P_FAISCEAU] = {0xc121516, 0x24c4b9},     // incoming_beam (entier, +0x4fc)
    [P_VIRAGE] = {0xc121516, 0x8458a2},       // wolf_turn_speed (réel, +0x490)
    // de la fumée qu'ils laissent, et de sa place :
    [P_SUIT] = {0xc121516, 0x2400801},        // follow_transform (composant, +0x40)
    [P_MINUTERIE] = {0xc121516, 0x800000},    // destroy_timer (réel, +0x38)
    [P_POSITION] = {0xc121516, 0xc02003},     // position (vec3)
    // de l'état du vaisseau du joueur, le temps d'un film (film.h) ; et P_CAMERA, écrite aussi :
    [P_INTOUCHABLE] = {0xc121516, 0x609d2b},  // invincibility (booléen, +0xd5)
    [P_RETICULE_VU] = {0xc121516, 0x60a02e},  // target_reticle_visible (booléen, +0xd8)
    // d'un chasseur abattu (vrille.h) ; et P_VIE :
    [P_TEMPS0] = {0xc121516, 0x22f04e},       // time0 (entier, +0x328 : ce que sa chute dure encore)
    [P_CHUTE] = {0xc121516, 0x23245b},        // wrk3 (entier, +0x35c : 0 ou 1 il tombe en roulant, 2 ou 3 en culbutant)
    [P_SENS_CHUTE] = {0xc121516, 0x236c6d},   // fail_rotate_clockwise (entier, +0x3a4 : -1 au hasard, 0 d'un côté, autre chose de l'autre)
};
enum { VARIABLE_VITESSE = 0xc1a6953, TYPE_ENNEMI = 0xc1bb2d2 };   // « sim.speed_factor », « enemy_base.vscript »
static uint64_t g_main;
static int g_vise_sure, g_ralenti_sur;   // les fonctions que demandent la visée et le ralenti sont bien là

static uint64_t fonction(int f) { return g_main + kFonctions[f].adresse; }
static int intacte(int f) {
    if (!memcmp(sar_guest_ptr(fonction(f)), kFonctions[f].debut, sizeof kFonctions[f].debut)) return 1;
    api->log("main+0x%x is not the expected function", kFonctions[f].adresse);
    return 0;
}
static int texte_intact(uint32_t adresse, const char *texte) {
    if (!strncmp(sar_guest_ptr(g_main + adresse), texte, strlen(texte))) return 1;
    api->log("main+0x%x is not \"%s\"", adresse, texte);
    return 0;
}

// Une valeur des scripts : 16 octets, puis le type (1 entier, 3 booléen, 4 réel, 5 vec2, 6 vec3, 7 vec4, 0x10 joueur, 0x12 composant, 0x13 entité)
typedef struct { _Alignas(8) uint8_t o[24]; } Valeur;
static Valeur valeur(uint8_t type, const void *octets, size_t n) {
    Valeur v = {{0}};
    memcpy(v.o, octets, n);
    v.o[16] = type;
    return v;
}
static uint64_t lire64(uint64_t a) { return *(const uint64_t *)sar_guest_ptr(a); }

// L'instance (le composant) du script appelé, et sa machine ; 0 si l'appel n'en a pas.
static uint64_t instance(uint64_t x0, uint64_t *vm) {
    *vm = x0 ? lire64(x0) : 0;
    return *vm ? lire64(*vm + 0x18) : 0;
}
// Appelle une fonction du moteur (x0 : machine, x1 : arguments, x8 : résultat) sur le fil du gestionnaire.
static void moteur(SarCpu *c, int f, uint64_t vm, const Valeur *args, Valeur *resultat) {
    memset(resultat, 0, sizeof *resultat);
    c->x[8] = (uint64_t)(uintptr_t)resultat;
    api->call(c, fonction(f), 2, vm, (uint64_t)(uintptr_t)args);
}

// Un tir du joueur a touché : le jeu l'ajoute au compte de la mission (+0x64), sauf si le projectile n'est pas le sien.
static void sur_coup(SarCpu *c) {
    uint64_t vm;
    const uint64_t moi = instance(c->x[0], &vm);
    const int32_t avant = moi ? *(const int32_t *)sar_guest_ptr(moi + 0x64) : 0;
    api->call_original(c);
    if (!moi) return;
    const int32_t apres = *(const int32_t *)sar_guest_ptr(moi + 0x64);
    if (g_trace) api->log("shot_hit: %d -> %d, of %d fired", avant, apres, *(const int32_t *)sar_guest_ptr(moi + 0x60));
    if (apres > avant) signaler(M_COUP);
}

// Une référence gardée par un script peut n'être qu'un nom (génération -2) : le moteur la retrouve et la complète.
// Rend 0 si elle ne mène à rien.
static int resoudre(SarCpu *c, uint64_t vm, uint64_t moi, Valeur *v) {
    const int entite = v->o[16] == 0x13;
    if (!entite && v->o[16] != 0x12) return 0;
    int32_t gen;
    memcpy(&gen, v->o + 8, sizeof gen);
    if (gen == -2) {
        const uint64_t o = api->call(c, fonction(entite ? F_ENTITE : F_COMPOSANT), 4, (uint64_t)(uintptr_t)v, lire64(moi + 8), vm, 0ull);
        gen = o ? *(const int32_t *)sar_guest_ptr(o + (entite ? 0x50 : 0x40)) : -1;
        const uint32_t type = v->o[16];
        memset(v, 0, sizeof *v);
        memcpy(v->o, &o, sizeof o), memcpy(v->o + 8, &gen, sizeof gen);
        v->o[16] = (uint8_t)type;
    }
    return lire64((uint64_t)(uintptr_t)v->o) != 0;
}
static void propriete(SarCpu *c, uint64_t vm, const Valeur *composant, int p, Valeur *resultat) {
    memset(resultat, 0, sizeof *resultat);
    c->x[8] = (uint64_t)(uintptr_t)resultat;
    api->call(c, fonction(F_PROPRIETE), 5, vm, (uint64_t)(uintptr_t)composant, g_main + kProprietes[p].nom,
              (uint64_t)kProprietes[p].cle, 0ull);
}
static int32_t entier(const Valeur *v) {
    int32_t n;
    memcpy(&n, v->o, sizeof n);
    return n;
}

// Le joueur pilote-t-il ? Les conditions du jeu : son script de réticule vit aussi pendant les chargements, les
// cinématiques et la pause (le temps du jeu y vaut 0), et n'y affiche rien.
// *fiche : celle de l'état de son vaisseau.
static int il_pilote(SarCpu *c, uint64_t vm, uint64_t moi, int *mouvement, int *camera, uint64_t *fiche) {
    Valeur racine, etat, v;
    *mouvement = -1, *camera = 0;
    memcpy(&racine, sar_guest_ptr(moi + 0x50), sizeof racine);
    if (!resoudre(c, vm, moi, &racine)) return 0;
    propriete(c, vm, &racine, P_VAISSEAU, &etat);
    if (!resoudre(c, vm, moi, &etat)) return 0;
    memcpy(fiche, etat.o, sizeof *fiche);
    propriete(c, vm, &etat, P_MOUVEMENT, &v);
    *mouvement = entier(&v);
    propriete(c, vm, &etat, P_CAMERA, &v);
    *camera = v.o[0] & 1;
    if ((*(const uint8_t *)sar_guest_ptr(moi + 0x4c) & 1) || *mouvement != 3 || *camera) return 0;
    moteur(c, F_PROPRIETAIRE, vm, NULL, &racine);   // le vaisseau d'un autre (Battle Mode) a aussi son réticule
    if (racine.o[16] != 0x10 || !(racine.o[8] | racine.o[9])) return 0;
    moteur(c, F_LOCAL, vm, &racine, &v);
    if (!(v.o[0] & 1)) {
        const uint64_t t = maintenant_ms();
        if (!a_plusieurs(t)) api->log("someone else is flying too: target lock and slow motion are off");
        atomic_store(&g_autre_ms, t ? t : 1);
        return 0;
    }
    float pas;
    moteur(c, F_TEMPS, vm, NULL, &v);
    memcpy(&pas, v.o, sizeof pas);
    return pas > 0;
}

// Où est dans le monde l'entité dont la référence est à `ref` ?
static int monde(SarCpu *c, uint64_t vm, uint64_t moi, uint64_t ref, V3 *p) {
    Valeur entite, m;
    memcpy(&entite, sar_guest_ptr(ref), sizeof entite);
    if (!resoudre(c, vm, moi, &entite) || entite.o[16] != 0x13) return 0;
    moteur(c, F_POSITION, vm, &entite, &m);
    memcpy(p, m.o, sizeof *p);
    return m.o[16] == 6 && fini(*p);
}
// Et à l'écran, un point du monde ? De 0 à 1 depuis le coin haut gauche ; 0 s'il est hors de l'image ou derrière la caméra.
static int projeter(SarCpu *c, uint64_t vm, V3 m, float p[3]) {
    Valeur args[6], ecran;
    const uint32_t oui = 1;
    const float cadre[4] = {0, 0, 1, 1};
    args[0] = valeur(6, &m, 12);
    moteur(c, F_JOUEUR, vm, NULL, &args[1]);
    for (int i = 2; i < 5; i++) args[i] = valeur(3, &oui, 1);
    args[5] = valeur(7, cadre, sizeof cadre);
    moteur(c, F_ECRAN, vm, args, &ecran);
    memcpy(p, ecran.o, 12);
    return p[2] > 0 && p[0] > 0 && p[0] < 1 && p[1] > 0 && p[1] < 1;   // (hors de l'image, le moteur rend le bord)
}

// Le jeu écrit ses boutons dans les textes par leur nom (« k_key_pad_a »), que game_control.glyphs relie à une image. Ici,
// chaque nom est relié à l'image du bouton que le joueur a sous le doigt, d'après sa manette et ses réglages (recomp.ini,
// pad_…). Décalages du moteur (build a7730d0f) : le contexte du fil, où +0xa18 mène aux textes ; +0x80 y est le fichier
// chargé, une table de pointeurs (+0x60) et leur nombre (+0x68). Une entrée : son nom (nom_glyphe), puis une image par
// plateforme : +0x28 par défaut, la seule que le jeu remplisse et regarde ; +0x60, celle de la PS3, garde ici celle
// d'origine : les polices, qui prennent toutes les images des entrées, la connaissent ainsi toujours.
enum { G_FENTE = 0xf0e24c8, G_TEXTES = 0xa18, G_FICHIER = 0x80, G_TABLE = 0x60, G_NOMBRE = 0x68, G_IMAGE = 0x28, G_ORIGINE = 0x60 };
static uint64_t g_lire_fente;   // nn::os::GetTlsValue
static atomic_ullong g_textes;  // ce que porte G_TEXTES, une fois trouvé

// Sur un fil du jeu : le contexte est rangé par fil. Celui qui présente les images l'a sans doute, celui des scripts
// toujours : le premier qui passe le trouve pour les autres. Les registres sont rendus tels quels.
static uint64_t trouver_textes(SarCpu *c) {
    uint64_t t = atomic_load(&g_textes);
    if (t || !g_lire_fente) return t;
    uint64_t garde[31];
    memcpy(garde, c->x, sizeof garde);
    const uint64_t fente = *(const uint32_t *)sar_guest_ptr(g_main + G_FENTE);
    const uint64_t contexte = fente ? api->call(c, g_lire_fente, 1, fente) : 0;
    memcpy(c->x, garde, sizeof garde);
    t = contexte ? lire64(contexte + G_TEXTES) : 0;
    if (t) atomic_store(&g_textes, t);
    return t;
}

static int g_souris;   // mode souris du runtime (réglage mouse_keyboard) : la souris du PC y est un Joy-Con 2 posé
static atomic_int g_souris_bouge;          // il a bougé depuis qu'il est posé (levé : la fenêtre n'a plus le focus)
// Le jeu passe à la visée à la souris quand ce Joy-Con posé bouge, et y reste tant qu'il est posé, avec d'autres commandes
// (propulsion et frein au stick droit, bombe sur A, B, X et Y) : le tir rapide et les gestes du stick droit s'effacent.
static int a_la_souris(void) { return g_souris && atomic_load(&g_souris_bouge); }
// nn::hid::GetJcmsStates(états, nombre, poignée) → nombre rendu, le plus récent d'abord ; un état fait 0x20 octets :
// déplacement +0x10 et +0x14, attributs +0x18 (bit 1 : posé). Poignée : manette, puis côté (1 : droit).
static void sur_souris(SarCpu *c) {
    const uint64_t etats = c->x[0], poignee = c->x[2];
    if ((int)api->call_original(c) < 1 || !etats || !poignee || *(const uint8_t *)sar_guest_ptr(poignee + 1) != 1) return;
    int32_t d[3];   // x, y, attributs
    memcpy(d, sar_guest_ptr(etats + 0x10), sizeof d);
    if (!(d[2] & 2)) atomic_store(&g_souris_bouge, 0);
    else if (d[0] || d[1]) atomic_store(&g_souris_bouge, 1);
}

#include "cibles.h"
#include "combat.h"
#include "tableau.h"
#include "cockpit.h"
#include "casse.h"
#include "film.h"
#include "vrille.h"

// Par-dessus l'image du jeu, pour chaque image présentée : le ralenti, la cible, et le marqueur sur le réticule.
static void dessiner(const SarHudCanvas *c, void *user) {
    (void)user;
    const uint64_t ns = maintenant_ns(), t = ns / 1000000u;
    Vise s;
    Montre m;
    LIRE(s, g_vise);
    LIRE(m, g_montre);
    if (c->height > 1) atomic_store(&g_rapport, (int)(c->width / c->height * 1000));
    Toile toile = {convexe_hud, c};
    film_dessiner(c, &toile, ns);
    const int vol = s.pilote && frais(ns, s.ns);
    const Endroit r = suite_lire(&s.reticule, ns);
    const int vu = vol && r.dedans;
    const float x = (vu ? r.x : 0.5f) * c->width, y = (vu ? r.y : 0.5f) * c->height;
    if (vol) cockpit_dessiner(c, &m, ns);
    if (vol) dessiner_ralenti(c, &toile, &m, x, y, ns);
    if (vol) casse_dessiner(c, &toile, &s, ns);
    if (vol) dessiner_cible(c, &toile, &s, x, y, ns);
    if (!vu) return;   // place inconnue : son et secousse seuls
    const int64_t abattu = age(t, &g_abattu_ms), touche = age(t, &g_coup_ms);
    if (reglage(R_ABATTU) && abattu < (int64_t)DUREE_ABATTU)
        marqueur(&toile, M_ABATTU, reglage(R_STYLE), reglage(R_TAILLE), abattu < 0 ? 0 : (float)abattu, x, y, c->scale);
    else if (reglage(R_MARQUEUR) && touche < (int64_t)DUREE_COUP)
        marqueur(&toile, M_COUP, reglage(R_STYLE), reglage(R_TAILLE), touche < 0 ? 0 : (float)touche, x, y, c->scale);
}

// Le jeu vient de placer les deux cadres du réticule : le proche, grand (paramètre du script à +0x30), et le lointain,
// petit (+0x48). Le marqueur va sur le lointain, celui qu'on pose sur l'ennemi ; leur ligne est celle des tirs.
static void sur_reticule(SarCpu *c) {
    trouver_textes(c);
    uint64_t vm;
    const uint64_t moi = instance(c->x[0], &vm);
    api->call_original(c);
    static atomic_flag occupe = ATOMIC_FLAG_INIT;
    if (!moi || atomic_flag_test_and_set(&occupe)) return;
    uint64_t garde[31], fiche = 0;
    memcpy(garde, c->x, sizeof garde);
    int mouvement, camera;
    int pilote = il_pilote(c, vm, moi, &mouvement, &camera, &fiche);
    const uint64_t ns = maintenant_ns(), t = ns / 1000000u, params = lire64(moi + 0x30);
    static uint64_t le_sien;   // un seul réticule compte : celui du premier joueur de cette machine qui vole
    if ((pilote || film_a_lui(fiche)) && le_sien != moi && !en_vol(t) && !film_tient(ns)) le_sien = moi;
    if (le_sien == moi) {
        g_etape++;
        if (film_etape(c, vm, moi, pilote, fiche, ns)) pilote = 0;   // film : le vaisseau attend
        V3 pres = {0}, loin = {0};
        float ecran[3] = {0};
        const int bons = pilote && params && monde(c, vm, moi, params + 0x30, &pres) && monde(c, vm, moi, params + 0x48, &loin);
        const int vu = bons && projeter(c, vm, loin, ecran);   // en looping, le réticule sort de l'image
        atomic_store(&g_pilote, pilote);
        static int32_t gen;
        const int nouveau = pilote && bonne(fiche) && (fiche != atomic_load(&g_etat_joueur) || lire_i(fiche + 0x40) != gen);
        if (nouveau) gen = lire_i(fiche + 0x40);
        if (pilote) {
            const uint64_t app = lire64(vm + 0x30);
            if (bonne(app)) atomic_store(&g_app, app);
            atomic_store(&g_etat_joueur, fiche);
            atomic_store(&g_pilote_ms, t ? t : 1);
        }
        viser(c, vm, moi, pilote, nouveau, bons, pres, loin, vu ? ecran : NULL, ns);
        cockpit_etape(c, vm, moi, pilote, fiche, ns);
        if (g_trace) {
            static uint64_t somme, pire, cout_dit;
            static int pas_comptes;
            const uint64_t d = maintenant_ns() - ns;
            somme += d, pas_comptes++, pire = d > pire ? d : pire;
            if (ns - cout_dit > 5000000000u) {
                api->log("check cost: %.3f ms a step, %.3f at most (%d steps), of which waiting for the physics %.3f, %.3f at most", (double)somme / pas_comptes * 1e-6, (double)pire * 1e-6, pas_comptes,
                         (double)g_attente / pas_comptes * 1e-6, (double)g_attente_max * 1e-6);
                g_attente = g_attente_max = 0;
                cout_dit = ns, somme = pire = 0, pas_comptes = 0;
            }
        }
        if (g_trace) {
            static uint64_t dernier;
            static int avant = -1;
            const int etat = (*(const uint8_t *)sar_guest_ptr(moi + 0x4c) & 1) | camera << 1 | (mouvement & 255) << 2 | pilote << 10;
            if (t - dernier >= 500 || !dernier || etat != avant) {
                float p[3] = {0};
                if (bons) projeter(c, vm, pres, p);
                uint64_t image = 0;
                api->game_clock(&image, NULL);
                api->log("reticle %llx frame %llu at %llu ms: flying %d (hidden %d, movement %d, forced camera %d), far (%.4f, %.4f, %.1f), "
                         "near (%.4f, %.4f, %.1f)", (unsigned long long)moi, (unsigned long long)image, (unsigned long long)t, pilote, etat & 1,
                         mouvement, camera, ecran[0], ecran[1], ecran[2], p[0], p[1], p[2]);
                dernier = t, avant = etat;
            }
        }
    }
    memcpy(c->x, garde, sizeof garde);
    atomic_flag_clear(&occupe);
}

// Le compteur de touches du HUD lit « enemies_killed » de l'état du vaisseau : un compte qui monte, un ennemi abattu.
static void sur_touches(SarCpu *c) {
    uint64_t vm;
    const uint64_t moi = instance(c->x[0], &vm);
    api->call_original(c);
    if (!moi) return;
    Valeur etat, compte;
    memcpy(&etat, sar_guest_ptr(moi + 0x138), sizeof etat);
    if (etat.o[16] != 0x12) return;
    uint64_t garde[31];
    memcpy(garde, c->x, sizeof garde);
    const uint64_t vaisseau = api->call(c, fonction(F_COMPOSANT), 4, (uint64_t)(uintptr_t)&etat, lire64(moi + 8), vm, 0ull);
    if (vaisseau && lire64(vaisseau)) {
        propriete(c, vm, &etat, P_ENNEMIS, &compte);
        const int32_t n = entier(&compte);
        static struct { uint64_t vaisseau; int32_t n; } vus[4];   // un par vaisseau suivi (écran partagé)
        int k = 0;
        while (k < 3 && vus[k].vaisseau != vaisseau && vus[k].vaisseau) k++;
        if (vus[k].vaisseau == vaisseau && n > vus[k].n) {
            if (g_trace) api->log("enemies_killed: %d -> %d", vus[k].n, n);
            signaler(M_ABATTU);
        }
        vus[k].vaisseau = vaisseau, vus[k].n = n;
    }
    memcpy(c->x, garde, sizeof garde);
}

// Les deux conditions du menu Eclipse Debug : vraies quand l'option est mise (d'après la PR 101 de SpaceAnimalsRecomp).
// La première montre les boutons « Debug » et « Hangar » : celui-ci charge un niveau absent du jeu, et l'écran de
// chargement ne finit jamais. Elle porte le nom du bouton qui la pose : le Hangar garde la réponse du jeu.
static int est_hangar(uint64_t x0) {
    static const char hangar[] = "Hangar Debug";
    const uint64_t vm = x0 ? lire64(x0) : 0, bloc = vm ? lire64(vm + 8) : 0, params = bloc ? lire64(bloc + 0x30) : 0;
    if (!params || *(const uint8_t *)sar_guest_ptr(params + 0x10) != 0xf) return 0;   // le premier paramètre, un texte
    const uint64_t nom = lire64(params);
    if (!nom) return 0;
    const char *s = sar_guest_ptr(nom);
    for (int i = 0; i < 96 && s[i]; i++)
        if (s[i] == 'H' && !strncmp(s + i, hangar, sizeof hangar - 1)) return 1;
    return 0;
}
static void condition_dev(SarCpu *c) {
    trouver_textes(c);   // dès le menu principal
    if (!reglage(R_DEV) || (c->pc == fonction(F_DEV_1) && est_hangar(c->x[0]))) {
        api->call_original(c);
        return;
    }
    uint64_t *out = sar_guest_ptr(c->x[8]);
    out[0] = 1, out[1] = 0, out[2] = 3;
}

// ------------------------------------------------------------------------------------------------- les icônes des boutons

static const struct { const char *nom; uint8_t bouton; } kNoms[] = {
    {"pad_button_a", SAR_PAD_A}, {"k_key_pad_a", SAR_PAD_A}, {"pad_button_b", SAR_PAD_B}, {"k_key_pad_b", SAR_PAD_B},
    {"pad_button_x", SAR_PAD_X}, {"k_key_pad_x", SAR_PAD_X}, {"action_boost", SAR_PAD_X},
    {"pad_button_y", SAR_PAD_Y}, {"k_key_pad_y", SAR_PAD_Y}, {"action_fire_bomb", SAR_PAD_Y},
    {"pad_button_lb", SAR_PAD_L}, {"k_key_pad_l", SAR_PAD_L}, {"pad_button_rb", SAR_PAD_R}, {"k_key_pad_r", SAR_PAD_R},
    {"pad_button_lt", SAR_PAD_ZL}, {"k_key_pad_zl", SAR_PAD_ZL}, {"pad_button_rt", SAR_PAD_ZR}, {"k_key_pad_zr", SAR_PAD_ZR},
    {"pad_button_plus", SAR_PAD_PLUS}, {"k_key_pad_plus", SAR_PAD_PLUS},
    {"pad_button_minus", SAR_PAD_MINUS}, {"k_key_pad_minus", SAR_PAD_MINUS},
    {"pad_button_ls", SAR_PAD_STICK_L}, {"k_key_pad_ls", SAR_PAD_STICK_L}, {"k_key_pad_left_stick_button", SAR_PAD_STICK_L},
    {"pad_button_rs", SAR_PAD_STICK_R}, {"k_key_pad_rs", SAR_PAD_STICK_R}, {"k_key_pad_right_stick_button", SAR_PAD_STICK_R},
    {"pad_button_up", SAR_PAD_UP}, {"k_key_pad_up", SAR_PAD_UP}, {"procon_k_key_pad_up", SAR_PAD_UP},
    {"pad_button_down", SAR_PAD_DOWN}, {"k_key_pad_down", SAR_PAD_DOWN}, {"procon_k_key_pad_down", SAR_PAD_DOWN},
    {"pad_button_left", SAR_PAD_LEFT}, {"k_key_pad_left", SAR_PAD_LEFT}, {"procon_k_key_pad_left", SAR_PAD_LEFT},
    {"pad_button_right", SAR_PAD_RIGHT}, {"k_key_pad_right", SAR_PAD_RIGHT}, {"procon_k_key_pad_right", SAR_PAD_RIGHT},
};

enum { M_JEU, M_SWITCH, M_PS4, M_PS5, M_XBOX };   // les marques d'icônes ; M_JEU : le jeu tel quel

// L'entrée dont l'image montre l'endroit `place` (SAR_HUD_IN_*) d'une manette de cette marque. Un bouton sans icône
// (palette, Guide, micro) ou un réglage « aucun » : trois points, pas la lettre du jeu, qui serait celle d'un autre bouton.
static const char *image_de(int marque, int place) {
    // Switch, PlayStation, Xbox : le nom d'une entrée du jeu, ou une image d'icones.h
    static const struct { const char *nintendo; int ps; const char *lettre; int xbox; } places[] = {
        [SAR_HUD_IN_SOUTH] = {"pad_button_b", I_CROIX, "pad_button_a", -1},
        [SAR_HUD_IN_EAST] = {"pad_button_a", I_ROND, "pad_button_b", -1},
        [SAR_HUD_IN_WEST] = {"pad_button_y", I_CARRE, "pad_button_x", -1},
        [SAR_HUD_IN_NORTH] = {"pad_button_x", I_TRIANGLE, "pad_button_y", -1},
        [SAR_HUD_IN_LSHOULDER] = {"pad_button_lb", I_L1, NULL, I_LB},
        [SAR_HUD_IN_RSHOULDER] = {"pad_button_rb", I_R1, NULL, I_RB},
        [SAR_HUD_IN_LTRIGGER] = {"pad_button_lt", I_L2, NULL, I_LT},
        [SAR_HUD_IN_RTRIGGER] = {"pad_button_rt", I_R2, NULL, I_RT},
        [SAR_HUD_IN_START] = {"pad_button_plus", I_OPTIONS, NULL, I_OPTIONS},
        [SAR_HUD_IN_BACK] = {"pad_button_minus", I_CREATE, NULL, I_VIEW},
    };
    switch (place) {   // les mêmes sur toutes les manettes ; la croix d'une seule pièce
    case SAR_HUD_IN_LSTICK: return "pad_button_ls";
    case SAR_HUD_IN_RSTICK: return "pad_button_rs";
    case SAR_HUD_IN_UP: return "procon_k_key_pad_up";
    case SAR_HUD_IN_DOWN: return "procon_k_key_pad_down";
    case SAR_HUD_IN_LEFT: return "procon_k_key_pad_left";
    case SAR_HUD_IN_RIGHT: return "procon_k_key_pad_right";
    case SAR_HUD_IN_TOUCHPAD: return kIcones[marque == M_PS4 || marque == M_PS5 ? I_PAVE : I_AUTRE].entree;
    }
    if (place < 0 || place >= (int)(sizeof places / sizeof *places) || !places[place].nintendo) return kIcones[I_AUTRE].entree;
    if (marque == M_SWITCH) return places[place].nintendo;
    if (marque == M_XBOX) return places[place].lettre ? places[place].lettre : kIcones[places[place].xbox].entree;
    return kIcones[marque == M_PS4 && place == SAR_HUD_IN_BACK ? I_SHARE : places[place].ps].entree;
}

// Les icônes à montrer : la marque, et la place de chaque bouton de la Switch. Sans manette branchée, la dernière reste.
static int marque_voulue(SarHudController *m) {
    static int derniere = SAR_HUD_PAD_NONE;
    *m = (SarHudController){.size = sizeof *m};
    if (!hud->controller(m)) return M_JEU;
    if (m->kind == SAR_HUD_PAD_NONE) m->kind = derniere;
    derniere = m->kind;
    const int ps4 = m->kind == SAR_HUD_PAD_PS4 || m->kind == SAR_HUD_PAD_PS3;
    switch (reglage(R_ICONES)) {
    case 1: return M_SWITCH;
    case 2: return ps4 ? M_PS4 : M_PS5;
    case 3: return M_XBOX;
    case 4: break;
    default:
        if (ps4) return M_PS4;
        if (m->kind == SAR_HUD_PAD_PS5) return M_PS5;
        if (m->kind == SAR_HUD_PAD_XBOX || m->kind == SAR_HUD_PAD_OTHER) return M_XBOX;
        if (m->kind == SAR_HUD_PAD_NINTENDO) return M_SWITCH;
    }
    memset(m->input, 0, sizeof m->input);   // le jeu tel quel : les réglages n'y changent rien
    return M_JEU;
}

static const char *nom_glyphe(uint64_t e) {   // un nom court est dans l'entrée même
    if (!(*(const uint8_t *)sar_guest_ptr(e + 0xb) & 0x60)) return sar_guest_ptr(e + 0xc);
    const uint64_t s = lire64(e + 0x10);
    return s ? sar_guest_ptr(s) : "";
}
static uint64_t entree_glyphe(uint64_t table, int n, const char *nom) {
    for (int i = 0; i < n; i++) {
        const uint64_t e = lire64(table + 8 * (uint64_t)i);
        if (e && !strcmp(nom_glyphe(e), nom)) return e;
    }
    return 0;
}
static uint64_t image_d_origine(uint64_t e) {
    const uint64_t o = e ? lire64(e + G_ORIGINE) : 0;
    return o ? o : e ? lire64(e + G_IMAGE) : 0;
}

// Relie chaque nom à son image ; rend le nombre de ceux dont le nom ou l'image manque.
static int poser_icones(uint64_t table, int n, int marque, const SarHudController *m) {
    int absents = 0;
    for (size_t k = 0; k < sizeof kNoms / sizeof *kNoms; k++) {
        const uint64_t e = entree_glyphe(table, n, kNoms[k].nom), origine = image_d_origine(e);
        if (!origine) {
            absents++;
            continue;
        }
        const uint64_t image = marque == M_JEU ? origine : image_d_origine(entree_glyphe(table, n, image_de(marque, m->input[kNoms[k].bouton])));
        absents += !image;
        *(uint64_t *)sar_guest_ptr(e + G_ORIGINE) = origine;
        *(uint64_t *)sar_guest_ptr(e + G_IMAGE) = image ? image : origine;
    }
    return absents;
}

// Chaque image présentée, sur le fil du jeu qui présente : presque toujours, rien n'a changé.
static void sur_image(SarCpu *c, uint64_t image, void *user) {
    (void)user;
    static uint64_t essai;
    uint64_t textes = atomic_load(&g_textes);
    if (!textes) {
        if (image < essai) return;
        essai = image + 30;
        textes = trouver_textes(c);
        static int dit;
        if (!textes && image > 3600 && !dit++) api->log("button icons: the game's texts were not found, its own icons stay");
        if (!textes) return;
    }
    static struct { uint64_t fichier, table; int n, marque; uint8_t place[16]; } pose;   // ce qui est relié
    SarHudController m;
    const int marque = marque_voulue(&m);
    const uint64_t fichier = lire64(textes + G_FICHIER);
    if (!fichier) return;
    const uint64_t table = lire64(fichier + G_TABLE);
    const int n = *(const int32_t *)sar_guest_ptr(fichier + G_NOMBRE);
    if (!table || n <= 0 || n > 4096) return;
    if (pose.fichier == fichier && pose.table == table && pose.n == n && pose.marque == marque && !memcmp(pose.place, m.input, 16)) return;
    if (image < essai) return;
    const int absents = poser_icones(table, n, marque, &m);
    if (absents) essai = image + 30;   // le fichier finit de se charger ? réessayé, puis laissé
    static int essais;
    if (absents && pose.fichier != fichier && ++essais < 20) return;
    static const char *const noms[] = {"the game's own", "Nintendo Switch", "PlayStation 4", "PlayStation 5", "Xbox"};
    api->log("button icons: %s (controller %d), %d names, %d missing", noms[marque], m.kind, (int)(sizeof kNoms / sizeof *kNoms) - absents, absents);
    pose.fichier = fichier, pose.table = table, pose.n = n, pose.marque = marque, essais = 0;
    memcpy(pose.place, m.input, 16);
}

// Au démarrage : donne au runtime les images dessinées (icones.h) à la place de celles que le jeu ne montre pas.
static int preparer_icones(void) {
    if (!SAR_HUD_HAS(hud, controller) || !SAR_HUD_HAS(hud, game_file)) return 0;
    for (int i = 0; i < I_NB; i++) {
        char chemin[128];
        snprintf(chemin, sizeof chemin, "data/game/ui/custom_glyphs/button_prompts/button_prompt_switch_%s.png.0.nvn_gen2.raw", kIcones[i].image);
        size_t n;
        uint8_t *o = icone_fichier(i, &n);
        const int fait = o && hud->game_file(chemin, o, n);
        free(o);
        if (!fait) return 0;
    }
    return 1;
}

// ---------------------------------------------------------------------------------------------------------- la manette

#define B(b) (1ull << (b))
#define ZONE_MORTE (7849.0f / 32767.0f)   // celle du runtime (input.cpp) pour le stick gauche
#define PERIME 80                         // ms sans nouvelle du réticule : le jeu est peut-être déjà dans un menu
// La courbe porte sur l'inclinaison, pas sur chaque axe : la direction reste celle du joueur, et le bord reste le bord.
static void courber(int32_t *px, int32_t *py, float e, int vif) {
    const float x = (float)*px, y = (float)*py, h = fminf(1, sqrtf(x * x + y * y) / 32767.0f);
    if (h <= ZONE_MORTE) {
        *px = *py = 0;
        return;
    }
    float v = powf((h - ZONE_MORTE) / (1 - ZONE_MORTE), e);
    if (vif && v < h) v = h;   // « Lively » : jamais plus mou que le jeu
    *px = (int32_t)(x * v / h), *py = (int32_t)(y * v / h);
}

// Un bouton que le mod prend au jeu : dès qu'il est tenu en vol, le jeu ne le voit plus jusqu'à ce qu'il soit relâché, même
// si un menu s'ouvre entre-temps. *pris : le mod l'a, et il est tenu.
static void prendre_bouton(SarPad *p, uint64_t bouton, int vol, int *pris) {
    if (!(p->buttons & bouton)) *pris = 0;
    else if (vol) *pris = 1;
    if (*pris) p->buttons &= ~bouton;
}

// (essais) RECOMP_EXTRAS_SET="78:cockpit_height=2,96:cockpit_clean=1" : des options changées en vol, sans rien écrire dans les
// réglages gardés. Les secondes sont celles de RECOMP_KEY_SCRIPT, depuis la première lecture des entrées. En plus des options :
// « without » (RECOMP_EXTRAS_COCKPIT), « delay » (RECOMP_EXTRAS_DELAY), « level » (le niveau de détail de l'intérieur détaillé), « film_without »
// (RECOMP_EXTRAS_FILM) et ce que valent les effets du film.
static const char *g_plan;
static void suivre_plan(uint64_t t) {
    static uint64_t debut;
    if (!debut) debut = t;
    while (g_plan) {
        char cle[32];
        float quand;
        int n, lu = 0;
        if (sscanf(g_plan, "%f:%31[a-z_]=%d%n", &quand, cle, &n, &lu) != 3 || !lu) {
            if (*g_plan) api->log("test plan: not understood from \"%.40s\"", g_plan);
            g_plan = NULL;
        } else if ((float)(t - debut) < quand * 1000) {
            return;
        } else {
            int fait = 1;
            if (!strcmp(cle, "without")) g_sans = n;
            else if (!strcmp(cle, "level")) g_niveau = n;
            else if (!strcmp(cle, "film_without")) g_film_sans = n;
            else if (!strcmp(cle, "film_lens")) g_film_lentille = n;
            else if (!strcmp(cle, "film_soft")) g_film_flou = n;
            else if (!strcmp(cle, "film_rush")) g_film_elan = n;
            else if (!strcmp(cle, "film_away")) g_prise_recul = n >= 40 && n <= 300 ? n : 100;
            else if (!strcmp(cle, "delay")) g_retard_image = (int64_t)borne((float)n, 0, 60) * 1000000;
            else {
                fait = 0;
                for (int r = 0; r < R_NB; r++)
                    if (!strcmp(cle, kReglages[r].cle) && n >= 0 && n <= kReglages[r].max) atomic_store(&g_reglage[r], n), fait = 1;
            }
            api->log("test plan: %s = %d at %.1f s%s", cle, n, (float)(t - debut) / 1000, fait ? "" : ", REFUSED");
            g_plan += lu;
            g_plan += *g_plan == ',';
        }
    }
}

static void filtre(SarPad *p, void *user) {
    (void)user;
    if (p->player != 0) return;
    static uint64_t debut;      // le début des appuis du tir rapide
    static int etat;            // tir rapide : 0 bouton relâché, 1 il tire, 2 retenu jusqu'au relâchement
    const uint64_t t = maintenant_ms();
    suivre_plan(t);
    const int film = film_tient(maintenant_ns()), vol = en_vol(t) && !film, souris = a_la_souris();   // film : il ne vole pas
    // Le temps du jeu, pour ce qui se compte dans le sien : au ralenti, il avance moins vite que celui-ci.
    static uint64_t avant_t;
    static double jeu;
    const double f = atomic_load(&g_facteur) / 1000.0;
    jeu += (double)(avant_t && t - avant_t < 250 ? t - avant_t : 0) * f, avant_t = t;
    const uint64_t tj = (uint64_t)jeu;
    // Au ralenti, il lit aussi la manette moins souvent : un appui bref y dure au moins une étape du jeu.
    static uint64_t bas_avant, jusqu[16];
    const uint64_t bas = p->buttons & 0xFFFF, neufs = bas & ~bas_avant;   // neufs : ceux qui viennent d'être appuyés
    for (int b = 0; b < 16; b++) {
        if (neufs & B(b)) jusqu[b] = t + (uint64_t)(22 / f);
        else if (!(bas & B(b)) && (vol || (film && b == SAR_PAD_PLUS)) && f < 0.95 && t < jusqu[b]) p->buttons |= B(b);   // (d'un film, seule la pause est au jeu)
    }
    bas_avant = bas;

    static const uint64_t boutons[] = {0, B(SAR_PAD_ZR), B(SAR_PAD_ZL), B(SAR_PAD_R), B(SAR_PAD_L), B(SAR_PAD_STICK_L),
                                       B(SAR_PAD_STICK_R), B(SAR_PAD_A)};
    const uint64_t bouton = souris ? 0 : boutons[reglage(R_TIR)];
    if (!(p->buttons & bouton)) {
        etat = 0;
    } else {
        // Un bouton qui tirait ne valide rien dans le menu qui suit : dès la pause, ou dès que le réticule ne donne plus
        // de nouvelles, plus aucun appui n'est envoyé tant qu'il reste tenu.
        if (etat && (p->buttons & B(SAR_PAD_PLUS))) etat = 2;
        const int frais = vol && atomic_load(&g_pilote) && age(t, &g_pilote_ms) < PERIME + (int)(25 / f - 25);
        if (!etat && frais && !(p->buttons & B(SAR_PAD_PLUS))) etat = 1, debut = tj;   // (+ : il referme le menu)
        if (etat) p->buttons &= ~(bouton | (frais ? B(SAR_PAD_A) : 0));
        if (etat == 1 && frais) {
            // Le jeu tire à l'appui, puis toutes les 0,11 s (7 images) tant que le bouton reste tenu, trois fois au
            // plus ; un appui qui tient tout entier dans ces 0,11 s est perdu, et 0,33 s de suite chargent un tir.
            // Au plus vite : tenu 190 ms, relâché 44 ms (deux lectures de la manette au moins), deux tirs à chaque fois,
            // soit 8,55 par seconde.
            static const struct { unsigned periode, tenu; } cadences[] = {{200, 100}, {133, 67}, {234, 190}};   // ms
            const int k = reglage(R_CADENCE);
            if ((tj - debut) % cadences[k].periode < cadences[k].tenu) p->buttons |= B(SAR_PAD_A);
        }
    }

    // La visée et le ralenti. Le même bouton pour deux options : le tir rapide passe d'abord, puis la visée.
    static const uint64_t de_visee[] = {B(SAR_PAD_ZL), B(SAR_PAD_L), B(SAR_PAD_STICK_L), B(SAR_PAD_STICK_R), B(SAR_PAD_LEFT)};
    static const uint64_t de_ralenti[] = {B(SAR_PAD_STICK_R), B(SAR_PAD_STICK_L), B(SAR_PAD_LEFT), B(SAR_PAD_ZL), B(SAR_PAD_L)};
    static int pris_v, pris_r;
    const int seul_a_bord = !a_plusieurs(t), mode = souris || !g_vise_sure || !seul_a_bord ? 0 : reglage(R_VERROU);
    uint64_t bv = mode ? de_visee[reglage(R_BOUTON_VERROU)] : 0;
    uint64_t br = reglage(R_RALENTI) && g_ralenti_sur && seul_a_bord ? de_ralenti[reglage(R_BOUTON_RALENTI)] : 0;
    if (bv == bouton) bv = 0;
    if (br == bouton || br == bv) br = 0;
    const int clic = (bas & (bv | br) & B(SAR_PAD_STICK_R)) != 0;
    prendre_bouton(p, bv, vol || film, &pris_v), prendre_bouton(p, br, vol || film, &pris_r);
    film_boutons(p, film, bas, neufs, souris ? B(SAR_PAD_R) | B(SAR_PAD_ZR) : bouton | B(SAR_PAD_A), bv | br);   // à la souris, le jeu tire de ceux-là, et A est une bombe
    if (film) p->buttons &= ~bouton;   // le tir rapide attend aussi : son bouton ne fait pas non plus ce qu'il fait dans le jeu (ZR : une vrille)
    // Un appui compte à l'instant où il commence, en vol. Tenu, le bouton le reste pendant une pause ou un à-coup du jeu : la
    // cible attend.
    if (mode != 2 || !bv) atomic_store(&g_verrou_mis, 0);   // (sans bouton, rien ne l'ôterait)
    else if (vol && (neufs & bv)) atomic_fetch_xor(&g_verrou_mis, 1);
    if (vol && (neufs & br)) atomic_fetch_add(&g_ralenti_appuis, 1);
    atomic_store(&g_verrou_tenu, pris_v), atomic_store(&g_ralenti_tenu, pris_r);
    static int dit_b = -1;
    if (g_trace && dit_b != (pris_v | pris_r << 1 | vol << 2 | etat << 3)) {
        dit_b = pris_v | pris_r << 1 | vol << 2 | etat << 3;
        api->log("buttons: lock %d, slow motion %d, flying %d, rapid fire %d", pris_v, pris_r, vol, etat);
    }

    // Le stick droit : une direction part une fois, et reste jusqu'à son retour au milieu.
    static int sens;             // celle qui est partie : 0 aucune, 1 haut, 2 bas, 3 gauche, 4 droite, 5 autre cible
    static int coup;             // gauche ou droite, en attente : un clic du stick peut encore l'annuler
    static int attendre;         // un clic l'incline un peu : rien ne part avant qu'il soit revenu au milieu
    static int au_milieu;        // il y est passé depuis que l'on vole : sinon, ni demi-tour ni looping
    static int clic_avant, cote;
    static uint64_t penche, clic_ms, jusque;   // jusque : une figure reste appuyée au moins jusque-là
    if (!vol) {   // menus, cinématiques : le reste de la manette tel quel
        sens = coup = au_milieu = 0, clic_avant = clic;
        return;
    }
    const int gestes_du_jeu = reglage(R_STICK_DROIT) && !souris;
    if (gestes_du_jeu || mode) {
        static const uint64_t gestes[] = {0, B(SAR_PAD_X), B(SAR_PAD_B), B(SAR_PAD_DOWN), B(SAR_PAD_UP), 0};
        const int ax = abs(p->rx), ay = abs(p->ry), m = ax > ay ? ax : ay;
        const int avant = sens, clic_utile = ((bv | br) & B(SAR_PAD_STICK_R)) != 0;
        int part = 0;
        if (m <= 18000 && !coup) penche = t;
        if (clic && !clic_avant) attendre = 1, clic_ms = t, coup = 0;
        clic_avant = clic;
        // D'un bord à l'autre d'un trait, le milieu passe entre deux lectures de la manette : c'est un autre coup de stick.
        if (sens == 5 && m > 18000 && ax > ay && (p->rx < 0 ? 3 : 4) != cote) sens = 0;
        if (m < 12000) {
            au_milieu = 1;
            part = coup, coup = 0;   // parti et revenu avant l'échéance : il compte
            if (!part && t >= jusque) sens = 0;
            if (!clic || t - clic_ms >= 120) attendre = 0;
        } else if (!sens && !attendre) {
            if (m > 18000 && !coup) coup = ay >= ax ? (p->ry > 0 ? 1 : 2) : (p->rx < 0 ? 3 : 4);
            // Un demi-tour ne se rattrape pas : si le clic du stick sert, laisser à ce clic le temps d'arriver.
            if (coup && (coup < 3 || !clic_utile || t - penche >= 45)) part = coup, coup = 0;
        }
        // Une cible verrouillée : gauche et droite en changent. Ni demi-tour ni looping non plus tant que le bouton en
        // demande une, ou juste après avoir perdu la dernière (« Press on » reste mis d'un combat à l'autre).
        const int demandee = (mode == 1 || mode == 3) ? pris_v : mode == 2 && atomic_load(&g_verrou_mis) && age(t, &g_verrouille_ms) < 1000;
        if (part >= 3 && (atomic_load(&g_verrouille) || demandee || !au_milieu)) {
            if (atomic_load(&g_verrouille) && au_milieu) atomic_store(&g_geste, part == 3 ? -1 : 1);
            sens = 5, jusque = t, cote = part;
        } else if (part && gestes_du_jeu) {
            sens = part, jusque = t + (uint64_t)(34 / f);
        }
        if (g_trace && sens != avant) api->log("right stick: move %d at %llu ms", sens, (unsigned long long)t);
        if (gestes_du_jeu) {
            p->rx = p->ry = 0;
            p->buttons &= ~(0xFull << 20);             // les directions du stick droit, dites aussi en boutons
            p->buttons |= gestes[sens];
        }
    }

    static const float exposants[] = {0, 1.8f, 1.0f, 0.6f};
    const float e = exposants[reglage(R_COURBE)];
    if (e > 0 && (p->lx || p->ly)) courber(&p->lx, &p->ly, e, reglage(R_COURBE) == 3);
}

// -------------------------------------------------------------------------------------------------------------- les sons
static void creer_sons(void) {
    static float s[SON_ABATTU_N];
    static const float hauteurs[3] = {1.0f, 0.965f, 1.035f};   // jamais deux fois de suite exactement le même coup
    for (int k = 0; k < SONS_STYLES; k++) {
        for (int v = 0; v < 3; v++) {
            son_coup(s, k, hauteurs[v]);
            g_son_coup[k][v] = hud->sound_create(s, SON_COUP_N, 1);
        }
        son_abattu(s, k);
        g_son_abattu[k] = hud->sound_create(s, SON_ABATTU_N, 1);
    }
    static float v[SON_VISEE_N];
    for (int k = 0; k < SONS_VISEE; k++) {
        son_visee(v, k);
        g_son_visee[k] = hud->sound_create(v, (uint32_t)kSonsVisee[k], 1);
    }
}

// ------------------------------------------------------------------------------------------------------ la page du mod

static uint32_t g_blanc;   // un texel blanc : les couleurs unies de l'aperçu

typedef struct { Toile t; SarDrawVert v[512]; uint16_t i[768]; uint32_t nv, ni; } Apercu;
static void convexe_apercu(Toile *t, const float *xy, int n, uint32_t col) {
    Apercu *a = (Apercu *)t;
    if (a->nv + (uint32_t)n > 512 || a->ni + 3u * (uint32_t)(n - 2) > 768) return;
    for (int k = 2; k < n; k++) {
        a->i[a->ni++] = (uint16_t)a->nv;
        a->i[a->ni++] = (uint16_t)(a->nv + (uint32_t)k - 1);
        a->i[a->ni++] = (uint16_t)(a->nv + (uint32_t)k);
    }
    for (int k = 0; k < n; k++) a->v[a->nv++] = (SarDrawVert){xy[2 * k], xy[2 * k + 1], 0.5f, 0.5f, col};
}
static void apercu(const SarUiCanvas *c, void *user) {
    (void)user;
    static float ms;
    static Apercu a;
    ms += c->dt * 1000.0f;
    if (ms > 2700) ms = 0;
    a = (Apercu){.t = {convexe_apercu, NULL}};
    const float x = c->width * 0.5f, y = c->height * 0.5f, u = c->scale, r = 13 * u;
    const float fond[8] = {0, 0, c->width, 0, c->width, c->height, 0, c->height};
    convexe_apercu(&a.t, fond, 4, 0x66281808u);
    const uint32_t vert = 0xCC7CFF4Au;   // un réticule, pour l'échelle
    trait(&a.t, x - r, y - r, x + r, y - r, 2 * u, vert), trait(&a.t, x + r, y - r, x + r, y + r, 2 * u, vert);
    trait(&a.t, x + r, y + r, x - r, y + r, 2 * u, vert), trait(&a.t, x - r, y + r, x - r, y - r, 2 * u, vert);
    // deux coups, puis un ennemi abattu (au ralenti : le vrai marqueur est deux fois plus rapide)
    const float quand[3] = {200, 800, 1400};
    for (int k = 0; k < 3; k++) {
        const int genre = k == 2 && reglage(R_ABATTU) ? M_ABATTU : M_COUP;
        if (genre == M_COUP && !reglage(R_MARQUEUR)) continue;
        marqueur(&a.t, genre, reglage(R_STYLE), reglage(R_TAILLE), (ms - quand[k]) * 0.5f, x, y, u);
    }
    SarDrawCmd cmd = {{0, 0, c->width, c->height}, g_blanc, 0, 0, a.ni};
    SarDrawList l = {a.v, a.i, &cmd, a.nv, a.ni, 1};
    c->triangles(c, &l, 1);
}

static void bascule(const SarUiBuilder *b, int r, const char *nom, const char *aide) {
    int v = reglage(r);
    if (b->row_toggle(b, kReglages[r].cle, nom, aide, &v)) changer(r, v != 0);
}
static void choix(const SarUiBuilder *b, int r, const char *nom, const char *aide, const char *const *noms) {
    int v = reglage(r);
    if (b->row_choice(b, kReglages[r].cle, nom, aide, noms, kReglages[r].max + 1, &v) && v >= 0 && v <= kReglages[r].max) changer(r, v);
}

static void curseur(const SarUiBuilder *b, int r, const char *nom, const char *aide, int bas, int haut, int pas, const char *format) {
    double v = reglage(r);
    if (b->row_range(b, kReglages[r].cle, nom, aide, bas, haut, pas, format, &v)) changer(r, v < bas ? bas : v > haut ? haut : (int)(v + 0.5));
}

// Le même bouton a été donné à deux options : le dire, plutôt que de laisser chercher pourquoi l'une ne fait rien.
static void options_combat(const SarUiBuilder *b) {
    static const int kTir[] = {-1, SAR_PAD_ZR, SAR_PAD_ZL, SAR_PAD_R, SAR_PAD_L, SAR_PAD_STICK_L, SAR_PAD_STICK_R, SAR_PAD_A};
    static const int kVisee[] = {SAR_PAD_ZL, SAR_PAD_L, SAR_PAD_STICK_L, SAR_PAD_STICK_R, SAR_PAD_LEFT};
    static const int kRalenti[] = {SAR_PAD_STICK_R, SAR_PAD_STICK_L, SAR_PAD_LEFT, SAR_PAD_ZL, SAR_PAD_L};
    const int tir = kTir[reglage(R_TIR)], visee = reglage(R_VERROU) ? kVisee[reglage(R_BOUTON_VERROU)] : -1;
    const int ralenti = reglage(R_RALENTI) ? kRalenti[reglage(R_BOUTON_RALENTI)] : -1;

    b->section(b, "Targeting");
    static const char *const modes[] = {"Off", "Hold the button", "Press on, press off", "Automatic"};
    static const char *const boutons[] = {"ZL (LT or L2)", "L (LB or L1)", "Left stick click", "Right stick click", "D-pad left"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;   // l'écran de démarrage ne sait pas encore ce que le jeu permet
    if (jeu && !g_vise_sure) b->text(b, SAR_UI_TONE_WARN, "Not available: something in this version of the game is not where it should be. The log says what.");
    choix(b, R_VERROU, "Target lock", "Locks on to the enemy nearest the reticle, and your shots go to it. Orange mark: your lasers reach it. "
          "Yellow: not yet. While locked, flick the right stick left or right for the next target. Automatic: shots lean toward what you aim at, "
          "and holding the button keeps the lock on one enemy.", modes);
    const int sans = !reglage(R_VERROU);
    b->disabled(b, sans);
    choix(b, R_BOUTON_VERROU, "Lock button", "It no longer does what it did before: with ZL (L2), tilt and roll left with L (L1).", boutons);
    if (visee >= 0 && visee == tir) b->text(b, SAR_UI_TONE_WARN, "Rapid fire already uses this button: pick another one here or there.");
    if (SUIVRE == AIDE)
        curseur(b, R_SUIVI, "Steering help", "While locked, push the left stick toward the enemy and the ship settles on it. It never turns without your push, lets go when something "
                "is in the way, and passes the enemy if you keep pushing all the way. 0: no help. Not in the cockpit view.", 0, 100, 5, "%.0f %%");
    if (SUIVRE == SEUL) curseur(b, R_SUIVI, "Follow strength", "For tests: how firmly the ship turns with the target by itself.", 0, 100, 5, "%.0f %%");
    curseur(b, R_FLECHIR, "Shot bending", "Your lasers turn toward the target when you aim within this angle of it. 0: they go straight ahead.", 0, 20, 1, "%.0f degrees");
    curseur(b, R_PORTEE, "Lock range", "From how far away a target can be locked. Lasers reach about half of the normal range.", 50, 150, 10, "%.0f %%");
    bascule(b, R_PARTIES, "Enemy parts", "On bosses, locks on to one part at a time: an arm, a hatch, a core. Gray: nothing hurts that part right now. Yellow up close: only a bomb does. Off: the whole boss.");
    b->disabled(b, 0);

    b->section(b, "Slow motion");
    static const char *const modes_r[] = {"Off", "Press on, press off", "Hold the button"};
    static const char *const boutons_r[] = {"Right stick click", "Left stick click", "D-pad left", "ZL (LT or L2)", "L (LB or L1)"};
    static const char *const durees[] = {"2 seconds", "3 seconds", "4 seconds", "6 seconds", "8 seconds", "12 seconds", "No limit"};
    static const char *const recharges[] = {"Slow", "Normal", "Fast"};
    if (jeu && !g_ralenti_sur) b->text(b, SAR_UI_TONE_WARN, "Not available: something in this version of the game is not where it should be. The log says what.");
    choix(b, R_RALENTI, "Slow motion", "Slows the game for a few seconds, to pick your shots. The sound, explosions and sparks keep their normal speed. It does nothing in an online match.", modes_r);
    b->disabled(b, !reglage(R_RALENTI));
    choix(b, R_BOUTON_RALENTI, "Slow motion button", NULL, boutons_r);
    if (ralenti >= 0 && ralenti == tir) b->text(b, SAR_UI_TONE_WARN, "Rapid fire already uses this button: pick another one here or there.");
    else if (ralenti >= 0 && ralenti == visee) b->text(b, SAR_UI_TONE_WARN, "Target lock already uses this button: pick another one here or there.");
    curseur(b, R_VITESSE, "Game speed", "The speed of the game in slow motion. The lower, the later the ship answers.", 20, 80, 5, "%.0f %%");
    choix(b, R_DUREE, "Length", "How long a full meter lasts.", durees);
    choix(b, R_RECHARGE, "Refill", "How fast the meter fills up again. Hits and kills fill it too.", recharges);
    b->disabled(b, 0);
}
static void options_cockpit(const SarUiBuilder *b) {
    static const char *const hauteurs[] = {"As in the game", "Raised", "High"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;
    b->section(b, "Cockpit view");
    b->text(b, SAR_UI_TONE_DIM, "The game has a view from the pilot's seat: press minus (View or Create; X with the game's N64 buttons) while flying the Arwing. These options bring it to life.");
    if (jeu && !g_vise_sure) b->text(b, SAR_UI_TONE_WARN, "Not available: something in this version of the game is not where it should be. The log says what.");
    bascule(b, R_COCKPIT, "Live screens", "The dashboard's three screens show what your ship is doing. Left: shield, wings, boost, laser, bombs, gold rings and kills. Middle: target or slow motion. "
            "Right: a radar, and your wingmen's shields. The game's own wing display and map make room for them.");
    b->disabled(b, !reglage(R_COCKPIT));
    choix(b, R_HAUSSE, "Dashboard height", "In the game, the screens sit half below the picture. Raised brings them into view and hides a little more of the sky. High can cover the foot of a boss's health bar.", hauteurs);
    bascule(b, R_EPURE, "Only the cockpit's gauges", "Hides the game's own shield, boost, ring and bomb gauges too, in this view only: the left screen shows them all.");
    b->disabled(b, !reglage(R_VERROU));
    bascule(b, R_VISEUR, "Targeting array", "A pane of glass beside the reticle shows the locked target as it turns, its distance and the part you aim at, and the health of bosses and aces. It needs Target lock, above, and does nothing with the mouse controls.");
    b->disabled(b, 0);
    if (jeu && !g_modeles_surs) return;
    bascule(b, R_INTERIEUR, "Detailed interior (test)", "Shows the interior made for the cutscenes, with more buttons and finer materials. In long missions its edges may shimmer.");
}
static void options_casse(const SarUiBuilder *b) {
    static const char *const quand[] = {"Off", "In slow motion", "Always"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;
    b->section(b, "Breakable parts");
    b->disabled(b, !reglage(R_VERROU));
    choix(b, R_CASSE, "Show the parts", "Marks the parts of the enemy you lock on to. Red: kills it. Yellow: cripples it. Flick the right stick left or right to pick one, then shoot. "
          "Star Wolf's ships have two wings to break, and engines that take more damage; bosses show the parts that can be hurt right now. Needs Target lock, above.", quand);
    if (reglage(R_CASSE) == 1 && !reglage(R_RALENTI)) b->text(b, SAR_UI_TONE_WARN, "Slow motion is off, above: turn it on, or pick Always here.");
    if (reglage(R_CASSE) && !reglage(R_PARTIES)) b->text(b, SAR_UI_TONE_WARN, "Enemy parts is off, above: a boss shows one mark only.");
    if (jeu && reglage(R_CASSE) && g_vise_sure && !g_loup_sur) b->text(b, SAR_UI_TONE_WARN, "Star Wolf's parts are not available: something in this version of the game is not where it should be. The log says what.");
    b->disabled(b, !reglage(R_VERROU) || !reglage(R_CASSE));
    curseur(b, R_AILE, "Hits to break a wing", "Star Wolf only. A charged shot or a bomb counts as three. A broken wing smokes, and that ship no longer rolls or loops.", 1, 8, 1, "%.0f");
    curseur(b, R_VIRAGE, "Turning lost with a wing", "Star Wolf only. How much slower a ship turns with one wing broken; with both, twice over. 0: no change.", 0, 80, 5, "%.0f %%");
    curseur(b, R_MOTEUR, "Engine damage", "Star Wolf only. What a shot does while the engines are picked. At 100, the same as anywhere else.", 100, 400, 25, "%.0f %%");
    b->disabled(b, 0);
    // vrille : « Any wing hit » se passe du verrou
    static const char *const vrilles[] = {"Off", "Picked wing", "Any wing hit"};
    choix(b, R_VRILLE, "Fighter spin-outs", "Your shot on an ordinary fighter's wing shoots it down at once: it rolls toward the lost wing, trailing smoke, then explodes. "
          "Picked wing: only the wing you picked while locked on (needs Show the parts). Any wing hit: every laser that lands on a wing.", vrilles);
    if (reglage(R_VRILLE) == 1 && !reglage(R_VERROU)) b->text(b, SAR_UI_TONE_WARN, "Target lock is off, above: there is no wing to pick. Turn it on, or pick Any wing hit here.");
    else if (reglage(R_VRILLE) == 1 && !reglage(R_CASSE)) b->text(b, SAR_UI_TONE_WARN, "Show the parts is off, above: there is no wing to pick. Turn it on, or pick Any wing hit here.");
    if (jeu && reglage(R_VRILLE) && !g_vrille_sure) b->text(b, SAR_UI_TONE_WARN, "Fighter spin-outs are not available: something in this version of the game is not where it should be. The log says what.");
    b->disabled(b, !reglage(R_VRILLE));
    curseur(b, R_VRILLE_AILE, "Wing size", "How much of a fighter counts as wing. Larger: more spin-outs.", 20, 90, 5, "%.0f %%");
    bascule(b, R_VRILLE_OS, "Wings come off", "The wing that was hit disappears, on the fighters built for it (so far the three-winged fighter seen in Corneria).");
    if (jeu && reglage(R_VRILLE) && reglage(R_VRILLE_OS) && g_vrille_sure && !g_vrille_os_sure) b->text(b, SAR_UI_TONE_WARN, "Wings can't come off: something in this version of the game is not where it should be. The log says what.");
    b->disabled(b, 0);
}

static void options_film(const SarUiBuilder *b) {
    static const char *const quand[] = {"Off", "Sometimes", "Often", "Every kill"};
    static const char *const styles[] = {"Mixed", "Follow the shot", "At the enemy"};
    static const char *const longueurs[] = {"Short", "Normal", "Long"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;
    b->section(b, "Kill cam");
    if (jeu && !g_film_sur) b->text(b, SAR_UI_TONE_WARN, "Not available: something in this version of the game is not where it should be. The log says what.");
    else if (jeu && !hud) b->text(b, SAR_UI_TONE_WARN, "Not available in this build of the game: see the top of this page.");
    b->disabled(b, !reglage(R_RALENTI));
    choix(b, R_FILM, "Kill cam", "When you shoot an enemy down in slow motion, another camera shows it, slower still. Your ship waits where it is and nothing can hurt it, until a second after you are back. "
          "Press any button other than fire to skip it. Arwing only; Star Wolf's ships always get one, bosses never.", quand);
    if (reglage(R_FILM) && !reglage(R_RALENTI)) b->text(b, SAR_UI_TONE_WARN, "Slow motion is off, above: the kill cam only plays in slow motion.");
    b->disabled(b, !reglage(R_RALENTI) || !reglage(R_FILM));
    choix(b, R_FILM_STYLE, "Camera", "Follow the shot: it rides behind your laser to the enemy. That needs Target lock, above, and some distance; it waits at the enemy otherwise.", styles);
    choix(b, R_FILM_LONG, "Length", "Up to about five seconds with the way back; short ones last two.", longueurs);
    bascule(b, R_FILM_FLOU, "Blurred background", "Keeps only the enemy in focus.");
    b->disabled(b, 0);
}

static void options(const SarUiBuilder *b, void *user) {
    (void)user;
    // Le moteur d'origine, sans l'extension « hud » : une mise à jour du lanceur l'a remis à la place de celui avec lequel le mod a été
    // installé (vu le 28 décembre : le film d'un tir réussi ne venait jamais). Rien de ce que le mod dessine ou fait entendre ne marche
    // alors, et seul le journal le disait.
    if (ui->host == SAR_UI_HOST_GAME && !hud) {
        b->section(b, "Part of this mod is off");
        b->text(b, SAR_UI_TONE_WARN, "This build of the game lacks the engine support this mod was installed with: the launcher probably updated the game and put the standard engine back. "
                                     "Until that support is restored, nothing this mod draws on screen or plays works: no hit marker, target marks, slow motion gauge, sounds, "
                                     "controller kick, matching button icons, mission timer or kill cam. Aiming help and slow motion themselves still work.");
    }
    b->section(b, "Hit markers");
    bascule(b, R_MARQUEUR, "Hit marker", "Flashes a mark on the reticle when one of your shots does damage.");
    static const char *const styles[] = {"Arwing wings", "Lock-on corners", "Classic X"};
    static const char *const tailles[] = {"Small", "Normal", "Large"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;   // l'écran de démarrage ne dessine pas les toiles
    choix(b, R_STYLE, "Style", jeu ? "The shape of the mark. The preview below plays at half speed." : "The shape of the mark. The game's own menu (F1 > Mods) shows a preview.", styles);
    choix(b, R_TAILLE, "Size", NULL, tailles);
    bascule(b, R_ABATTU, "Mark kills", "A bigger orange mark, with its own sound and a stronger kick, when an enemy goes down.");
    static const char *const sons[SONS_STYLES] = {[SON_PLASMA] = "Plasma punch", [SON_DOUBLE] = "Double tap", [SON_BOUCLIER] = "Shield hit"};
    const int avant = reglage(R_SON);
    choix(b, R_SON, "Sound", jeu ? "The sound of a hit and of a kill. It plays when you pick it." : "The sound of a hit and of a kill. In the game's own menu (F1 > Mods), it plays when you pick it.", sons);
    if (jeu && hud && reglage(R_SON) != avant) {   // un coup, pour choisir à l'oreille
        const float v = (float)reglage(R_VOLUME) / 100.0f;
        if (v > 0 && g_son_coup[reglage(R_SON)][0]) hud->sound_play(g_son_coup[reglage(R_SON)][0], v * v, 0);
    }
    double vol = reglage(R_VOLUME);
    if (b->row_range(b, kReglages[R_VOLUME].cle, "Sound volume", "All the sounds of this mod. 0: no sound.", 0, 100, 5, "%.0f %%", &vol))
        changer(R_VOLUME, vol < 0 ? 0 : vol > 100 ? 100 : (int)(vol + 0.5));
    static const char *const forces[] = {"Off", "Light", "Medium", "Strong"};
    choix(b, R_SECOUSSE, "Controller kick", "A short rumble when a shot does damage, on top of the game's own rumble.", forces);
    static const float hauteurs[] = {130, 165, 205};   // la marque d'un ennemi abattu, au plus large
    if (jeu && (reglage(R_MARQUEUR) || reglage(R_ABATTU))) b->canvas(b, "preview", 0, hauteurs[reglage(R_TAILLE)], apercu, NULL);

    b->section(b, "Controls in flight");
    if (g_souris) b->text(b, SAR_UI_TONE_DIM, "The mouse controls are on: once the mouse moves, rapid fire and the right stick's moves do nothing until the window loses focus.");
    static const char *const boutons[] = {"Off", "ZR (RT or R2)", "ZL (LT or L2)", "R (RB or R1)", "L (LB or L1)", "Left stick click", "Right stick click", "The fire button"};
    static const char *const cadences[] = {"5 a second", "7.5 a second", "As fast as the game allows"};
    choix(b, R_TIR, "Rapid fire", "Hold this button to keep firing. It no longer does what it did before: with ZR, tilt right with R. "
          "\"The fire button\" gives up charged shots.", boutons);
    choix(b, R_CADENCE, "Rapid fire speed", "The Arwing's lasers can't fire more than 8.5 times a second, however fast you press.", cadences);
    bascule(b, R_STICK_DROIT, "Moves on the right stick", "Up: boost. Down: brake. Left: U-turn (in open areas). Right: somersault. The buttons keep working; the right stick no longer looks around.");
    static const char *const courbes[] = {"As in the game", "Precise", "Linear", "Lively"};
    choix(b, R_COURBE, "Left stick curve", "Precise: finer aim near the center. Linear: even all the way. Lively: turns harder with less movement. All reach full speed at the edge.", courbes);

    options_combat(b);
    options_film(b);
    options_casse(b);
    options_cockpit(b);

    b->section(b, "Buttons on screen");
    static const char *const icones[] = {"Match my controller", "Nintendo Switch", "PlayStation", "Xbox", "As in the game"};
    choix(b, R_ICONES, "Button icons", "Match my controller: the button you really press, as your controller shows it, also after you remap it. "
          "Pick a brand if yours is taken for another. As in the game: the Switch's names, whatever your mapping.", icones);

    b->section(b, "The game");
    bascule(b, R_CHRONO, "Mission timer", "Shows the time spent in the mission. Takes effect the next time the game starts.");
    bascule(b, R_BANDES, "Black bars in cutscenes", "Off: the cutscenes fill the height of the screen.");

    b->section(b, "Developers' hidden menu");
    bascule(b, R_DEV, "Unlock it", "Mission select, unlocks and cheats: press minus (View or Back) on the main menu or in the pause menu. "
            "It writes to your save: copy your save folder first.");
}

static void page_du_mod(void) {
    static const uint8_t blanc[4] = {255, 255, 255, 255};
    g_blanc = ui->texture_create(ui->ctx, 1, 1, blanc, 4, 0);
    SarUiPage p = {.size = sizeof p, .layout = SAR_UI_LAYOUT_CONTENT, .id = "options", .title = "Star Fox Extras", .build = options};
    ui->page(ui->ctx, &p);
}

// ---------------------------------------------------------------------------------------------------------- les entrées

SAR_PLUGIN_EXPORT int sar_plugin_init(const SarPluginApi *a, uint32_t version, const char **message) {
    if (version < 1 || a->size < offsetof(SarPluginApi, extension) + sizeof a->extension) {
        *message = "Star Fox Extras: this SpaceAnimalsRecomp is too old for this mod";
        return 1;
    }
    if (strcmp(a->game_version, "2.0.0") != 0) {
        *message = "Star Fox Extras: made for update 1.2.0 of the game";
        return 1;
    }
    api = a;
    const char *trace = a->cfg_get("RECOMP_EXTRAS_LOG");
    g_trace = trace && *trace && *trace != '0';
    const char *joueur = a->cfg_get("RECOMP_EXTRAS_PLAYER");
    g_joueur = joueur && *joueur == '1';
    const char *retard = a->cfg_get("RECOMP_EXTRAS_DELAY");
    if (retard && *retard) g_retard_image = (int64_t)borne((float)atoi(retard), 0, 60) * 1000000;
    lire_reglages(lire_du_jeu, NULL);
    g_main = a->module_base("main");
#ifdef _WIN32   // (ailleurs, le runtime n'a pas ce mode)
    const char *souris = a->cfg_get("RECOMP_MOUSE_KEYBOARD");
    static const char *const vrais[] = {"1", "true", "yes", "on", "oui", "vrai"};
    char mot[8] = "";
    if (souris) sscanf(souris, " %7[A-Za-z0-9]", mot);
    for (size_t k = 0; k < sizeof vrais / sizeof *vrais; k++) g_souris |= !_stricmp(mot, vrais[k]);
#endif
    if (g_souris && !a->override_symbol("_ZN2nn3hid13GetJcmsStatesEPNS0_9JcmsStateEiRKNS0_10JcmsHandleE", sur_souris))
        a->log("the mouse can't be watched: rapid fire and the right stick's moves work all the time");

    int icones = 0;
    hud = sar_hud_get(a);
    if (hud) {
        creer_sons();
        hud->on_draw(dessiner, NULL);
        hud->cutscene_bars(reglage(R_BANDES));
        if (reglage(R_CHRONO) && !hud->engine_variable("eclipse.hud_show_mission_timer", "true"))
            a->log("the mission timer could not be set");
        icones = preparer_icones();
    } else {
        a->log("no \"hud\" extension: no hit marker, sound or kick, no timer or cutscene option");
    }

    int moteur_sur = 1;
    for (int f = F_POSITION; f < F_NB_APPELS; f++) moteur_sur &= intacte(f);
    const int coups = intacte(F_COUP) && a->override_address(fonction(F_COUP), sur_coup);
    const int reticule = moteur_sur && intacte(F_RETICULE) && a->override_address(fonction(F_RETICULE), sur_reticule);
    const int touches = moteur_sur && intacte(F_TOUCHES) && a->override_address(fonction(F_TOUCHES), sur_touches);
    const int dev = intacte(F_DEV_1) && intacte(F_DEV_2) && a->override_address(fonction(F_DEV_1), condition_dev) &&
                    a->override_address(fonction(F_DEV_2), condition_dev);
    if (icones && intacte(F_GLYPHE)) g_lire_fente = a->guest_symbol("_ZN2nn2os11GetTlsValueENS0_7TlsSlotE");
    icones = g_lire_fente && a->on_guest_frame(sur_image, NULL);
    if (reticule) a->input_filter(filtre, NULL);   // sans le réticule, rien ne dit si le joueur pilote
    int visee = reticule && texte_intact(TYPE_ENNEMI, "enemy_base.vscript") && texte_intact(kProprietes[P_CIBLE].nom, "DBG_target") &&
                texte_intact(kProprietes[P_STICK].nom, "move_input") && texte_intact(kProprietes[P_STICK_AJUSTE].nom, "move_input_adjusted");
    for (int f = F_ROTATION; f < F_FIN_VISEE; f++) visee = visee && intacte(f);
    for (int f = F_VOL_ARWING; f < F_FIN_VISEE; f++)
        visee = visee && a->override_address(fonction(f), f <= F_VOL_SOUSMARIN ? sur_vol : f == F_TOURELLE ? sur_tourelle : sur_tir);
    g_vise_sure = visee;
    g_regarde = visee;
    for (int f = F_RAYON; f < F_FIN_VUE; f++) g_regarde = g_regarde && intacte(f);
    const int vecteurs = a->size >= offsetof(SarPluginApi, vreg_set) + sizeof a->vreg_set && a->vreg_get && a->vreg_set;
    g_ralenti_sur = reticule && vecteurs && texte_intact(VARIABLE_VITESSE, "sim.speed_factor") && intacte(F_VARIABLE) && a->on_guest_frame(sur_presentation, NULL);
    const int effets = g_effets_surs = g_ralenti_sur && a->is_hooked(fonction(F_EFFETS)) && intacte(F_EFFETS) && a->override_address(fonction(F_EFFETS), sur_effets);
    // la vue intérieure : sans l'une de ces fonctions, le reste marche encore
    const char *sans = a->cfg_get("RECOMP_EXTRAS_COCKPIT");
    g_sans = sans && *sans ? atoi(sans) : 0;
    g_plan = a->cfg_get("RECOMP_EXTRAS_SET");
    const int camera = visee && intacte(F_CAMERA) && a->override_address(fonction(F_CAMERA), sur_camera);
    g_panneaux_surs = visee && intacte(F_EVENEMENT) && panneaux_connus();
    int modeles = visee && texte_intact(kProprietes[P_VISIBLE].nom, "visible") && texte_intact(kProprietes[P_PIVOT].nom, "pivot_position");
    for (int f = F_MODELES; f <= F_SANS_LUMIERE_CORPS; f++) modeles = modeles && intacte(f);
    g_modeles_surs = modeles && a->override_address(fonction(F_LAMPES), sur_lampes) && a->override_address(fonction(F_CORPS), sur_corps) && a->override_address(fonction(F_MODELES), sur_modeles);
    g_loup_sur = visee && intacte(F_LOUP) && a->override_address(fonction(F_LOUP), sur_loup);
    const int trainee = visee && texte_intact(NOM_TRAINEE, "enemy_smoke_trail.vscript");   // la fumée du jeu : casse, vrille
    g_fumee_sure = g_loup_sur && intacte(F_FUMEE) && trainee;
    // vrille : sans la fumée ou l'aile cachée, le reste marche encore
    const char *ailes = a->cfg_get("RECOMP_EXTRAS_WINGS");
    g_vrille_toutes = ailes && !strcmp(ailes, "all");
    g_vrille_sure = visee && intacte(F_IMPACT_MOTIF) && intacte(F_IMPACT_BASE) && a->override_address(fonction(F_IMPACT_MOTIF), sur_impact) &&
                    a->override_address(fonction(F_IMPACT_BASE), sur_impact);
    g_vrille_fumee = g_vrille_sure && trainee;
    g_vrille_os_sure = g_vrille_sure && intacte(F_OS) && texte_intact(NOM_ANIMATION, "enemy_animation_controller.vscript");
    // le film : sans le tir ou les effets, il marche encore
    const char *sans_film = a->cfg_get("RECOMP_EXTRAS_FILM");
    g_film_sans = sans_film && *sans_film ? atoi(sans_film) : 0;
    g_film_sur = camera && g_ralenti_sur && intacte(F_VUE) && intacte(F_PROJECTION) && intacte(F_EVENEMENT) && texte_intact(NOM_JAUGES, "hud_root_controller.vscript") &&
                 texte_intact(CACHER_JAUGES, "handle_signal_hide_full_hud");
    g_film_flou_sur = g_film_sur && texte_intact(NOM_FLOU, "arwing_custom_radial_blur.vscript");
    for (int f = F_CMD_DEBUT; f <= F_CMD_FIN; f++) g_film_flou_sur = g_film_flou_sur && intacte(f);
    g_film_tir_sur = g_film_sur && intacte(F_TOURNER) && intacte(F_PROJECTILE) && a->override_address(fonction(F_PROJECTILE), sur_projectile);
    a->log("ready: hits %d, reticle and controls %d, kills %d, developer menu %d (%s), mouse controls %s, button icons %d, targeting %d, "
           "slow motion %d (effects %d), cockpit models %d camera %d panels %d, breakable parts %d (smoke %d), kill cam %d (shots %d, blur %d), fighter spin-outs %d (smoke %d, wings off %d%s)", coups, reticule, touches, dev, reglage(R_DEV) ? "on" : "off", g_souris ? "on" : "off", icones, visee,
           g_ralenti_sur, effets, g_modeles_surs, camera, g_panneaux_surs, g_loup_sur, g_fumee_sure, g_film_sur, g_film_tir_sur, g_film_flou_sur, g_vrille_sure, g_vrille_fumee, g_vrille_os_sure, g_vrille_toutes ? ", tried on every fighter" : "");
    if (g_trace)
        a->log("settings: lock %d with button %d, steering help %d, bending %d, range %d, parts %d; slow motion %d with button %d, speed %d, length %d, refill %d; rapid fire %d; "
               "cockpit screens %d, height %d, clean %d, targeting %d, interior %d, without %d; breakable parts %d, wing hits %d, engine damage %d, turning lost %d; "
               "kill cam %d, style %d, length %d, blur %d, without %d; fighter spin-outs %d, wing size %d, wings off %d; picture delay %d ms", reglage(R_VERROU), reglage(R_BOUTON_VERROU), reglage(R_SUIVI), reglage(R_FLECHIR), reglage(R_PORTEE), reglage(R_PARTIES), reglage(R_RALENTI),
               reglage(R_BOUTON_RALENTI), reglage(R_VITESSE), reglage(R_DUREE), reglage(R_RECHARGE), reglage(R_TIR), reglage(R_COCKPIT), reglage(R_HAUSSE), reglage(R_EPURE),
               reglage(R_VISEUR), reglage(R_INTERIEUR), g_sans, reglage(R_CASSE), reglage(R_AILE), reglage(R_MOTEUR), reglage(R_VIRAGE), reglage(R_FILM), reglage(R_FILM_STYLE), reglage(R_FILM_LONG), reglage(R_FILM_FLOU), g_film_sans, reglage(R_VRILLE), reglage(R_VRILLE_AILE), reglage(R_VRILLE_OS), (int)(g_retard_image / 1000000));
    return 0;
}

SAR_PLUGIN_EXPORT int sar_ui_init(const SarUiApi *u, uint32_t version, const char **message) {
    (void)version, (void)message;
    ui = u;
    if (u->host == SAR_UI_HOST_LAUNCHER) lire_reglages(u->setting_get, u->ctx);   // le jeu les a déjà lus
    page_du_mod();
    return 0;
}
