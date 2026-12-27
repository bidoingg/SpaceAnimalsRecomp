// Star Fox Extras : greffon de SpaceAnimalsRecomp (page « Options » du mod, F1 > Mods, ou l'écran de démarrage).
//
//   - marqueur de coup au but : dessin sur le réticule, son et secousse de la manette ; un autre pour un ennemi abattu ;
//   - tir rapide sur un bouton au choix ;
//   - propulsion, frein, demi-tour et looping sur le stick droit ;
//   - courbe du stick gauche ;
//   - icônes des boutons d'après la manette : PlayStation, Xbox ou Switch (icones.h) ;
//   - chronomètre de mission, cinématiques sans bandes noires, menu des développeurs.
//
//   gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -I recomp/runtime
//       -o starfox-extras.dll tools/plugin/starfox-extras/starfox_extras.c      (Linux : -fPIC, -lm, libstarfox-extras.so)
// à placer dans mods/starfox-extras/plugin/, avec mod.json dans mods/starfox-extras/ (voir README.md).
//
// Tout ce qui touche au jeu passe par des gestionnaires de ses scripts, appelés par pointeur : aucun hooks.txt, donc
// aucune reconstruction. Les adresses sont celles du build a7730d0f (mise à jour 1.2.0 du jeu, « 2.0.0 » pour l'API) ;
// le début de chaque fonction est comparé avant tout remplacement, et un écart retire la seule option concernée.
//
// RECOMP_EXTRAS_LOG=1 : position du réticule, coups au but et ennemis abattus dans le journal (essais).
#include "icones.h"
#include "plugin/sar_hud.h"
#include "plugin/sar_ui.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const SarPluginApi *api;   // NULL dans le launcher
static const SarHudApi *hud;      // NULL sur un runtime sans l'extension « hud »
static const SarUiApi *ui;
static int g_trace;

// ------------------------------------------------------------------------------------------------------------ réglages

enum {
    R_MARQUEUR, R_STYLE, R_TAILLE, R_ABATTU, R_VOLUME, R_SECOUSSE,       // coups au but
    R_TIR, R_CADENCE, R_STICK_DROIT, R_COURBE,                         // commandes
    R_ICONES,                                                          // icônes des boutons
    R_CHRONO, R_BANDES, R_DEV,                                         // jeu
    R_NB
};
static const struct { const char *cle; int defaut, max; } kReglages[R_NB] = {
    [R_MARQUEUR] = {"hit_marker", 1, 1},       [R_STYLE] = {"marker_style", 0, 2},
    [R_TAILLE] = {"marker_size", 1, 2},        [R_ABATTU] = {"kill_marker", 1, 1},
    [R_VOLUME] = {"sound_volume", 60, 100},    [R_SECOUSSE] = {"controller_kick", 2, 3},
    [R_TIR] = {"rapid_fire", 1, 7},            [R_CADENCE] = {"rapid_fire_rate", 2, 2},
    [R_STICK_DROIT] = {"right_stick_moves", 1, 1}, [R_COURBE] = {"left_stick_curve", 0, 3},
    [R_ICONES] = {"button_icons", 0, 4},
    [R_CHRONO] = {"mission_timer", 0, 1},      [R_BANDES] = {"cutscene_bars", 1, 1},
    [R_DEV] = {"developer_menu", 0, 1},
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

static uint64_t maintenant_ms(void) {
    uint64_t ns = 0;
    api->game_clock(NULL, &ns);
    return ns / 1000000u;
}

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

// Le réticule à l'écran, de 0 à 1 : x et y dans un seul mot, écrits par un fil du jeu, lus par le fil d'affichage.
static _Atomic uint64_t g_reticule, g_reticule_ms, g_reticule_calcule;   // la dernière : pas encore à l'écran
static _Atomic uint64_t g_pilote_ms;               // la dernière image où le joueur pilotait
static _Atomic uint64_t g_coup_ms, g_abattu_ms;   // le dernier coup au but, le dernier ennemi abattu
static _Atomic uint64_t g_son_ms;                  // le dernier son d'un coup au but
static int g_son_coup[3], g_son_abattu;

// L'âge en ms d'un instant noté par un autre fil (qui peut l'avoir noté juste après `t` : négatif) ; 0 : jamais noté.
static int64_t age(uint64_t t, _Atomic uint64_t *quand) {
    const uint64_t q = atomic_load(quand);
    return q ? (int64_t)(t - q) : INT64_MAX;
}
static int en_vol(uint64_t t) { return age(t, &g_pilote_ms) < 250; }   // ni menu, ni pause, ni cinématique

static void signaler(int genre) {
    const uint64_t t = maintenant_ms();
    if (g_trace) api->log("%s at %llu ms", genre == M_ABATTU ? "kill" : "hit", (unsigned long long)t);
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
        const int son = genre == M_ABATTU ? g_son_abattu : g_son_coup[atomic_fetch_add(&tour, 1) % 3];
        if (son) hud->sound_play(son, vol * vol, 0);
    }
}

static void dessiner(const SarHudCanvas *c, void *user);
static void convexe_hud(Toile *t, const float *xy, int n, uint32_t col) {
    const SarHudCanvas *c = t->cible;
    c->fill(c, xy, n, col);
}
static void dessiner(const SarHudCanvas *c, void *user) {
    (void)user;
    const uint64_t t = maintenant_ms();
    if (age(t, &g_reticule_ms) > 200) return;   // place inconnue : son et secousse seuls
    const uint64_t mot = atomic_load(&g_reticule);
    float xy[2];
    memcpy(xy, &mot, sizeof xy);
    const float x = xy[0] * c->width, y = xy[1] * c->height;
    if (!(x >= 0 && x <= c->width && y >= 0 && y <= c->height)) return;   // hors de l'image, ou NaN
    Toile toile = {convexe_hud, c};
    const int64_t abattu = age(t, &g_abattu_ms), touche = age(t, &g_coup_ms);
    if (reglage(R_ABATTU) && abattu < (int64_t)DUREE_ABATTU)
        marqueur(&toile, M_ABATTU, reglage(R_STYLE), reglage(R_TAILLE), abattu < 0 ? 0 : (float)abattu, x, y, c->scale);
    else if (reglage(R_MARQUEUR) && touche < (int64_t)DUREE_COUP)
        marqueur(&toile, M_COUP, reglage(R_STYLE), reglage(R_TAILLE), touche < 0 ? 0 : (float)touche, x, y, c->scale);
}

// ------------------------------------------------------------------------------------- les scripts du jeu (adresses)

// (décalages dans main ; les quatre premiers mots de chaque fonction, vérifiés avant tout remplacement)
enum {
    F_COUP, F_RETICULE, F_TOUCHES, F_DEV_1, F_DEV_2,                               // gestionnaires remplacés
    F_POSITION, F_JOUEUR, F_PROPRIETAIRE, F_LOCAL, F_TEMPS, F_ECRAN,               // fonctions du moteur appelées
    F_PROPRIETE, F_COMPOSANT, F_ENTITE, F_NB_APPELS,
    F_GLYPHE = F_NB_APPELS, F_NB                                                   // code lu, dont dépendent des décalages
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
};
// Les propriétés lues : leur nom dans main, et la clé que le compilateur du jeu y associe
enum { P_ENNEMIS, P_VAISSEAU, P_MOUVEMENT, P_CAMERA };
static const struct { uint32_t nom, cle; } kProprietes[] = {
    [P_ENNEMIS] = {0xc0520d7, 0x20340d},      // enemies_killed (entier)
    [P_VAISSEAU] = {0xc1e665e, 0x240680b},    // vehicle_state (composant)
    [P_MOUVEMENT] = {0xc0ad21e, 0x200000},    // movement_state (entier ; 3 : le joueur vole)
    [P_CAMERA] = {0xc15d2d7, 0x60a735},       // forced_cam_state (booléen)
};
static uint64_t g_main;

static uint64_t fonction(int f) { return g_main + kFonctions[f].adresse; }
static int intacte(int f) {
    if (!memcmp(sar_guest_ptr(fonction(f)), kFonctions[f].debut, sizeof kFonctions[f].debut)) return 1;
    api->log("main+0x%x is not the expected function", kFonctions[f].adresse);
    return 0;
}

// Une valeur des scripts : 16 octets, puis le type (3 booléen, 6 vec3, 7 vec4, 0x10 joueur, 0x12 composant, 0x13 entité)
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
static int il_pilote(SarCpu *c, uint64_t vm, uint64_t moi, int *mouvement, int *camera) {
    Valeur racine, etat, v;
    *mouvement = -1, *camera = 0;
    memcpy(&racine, sar_guest_ptr(moi + 0x50), sizeof racine);
    if (!resoudre(c, vm, moi, &racine)) return 0;
    propriete(c, vm, &racine, P_VAISSEAU, &etat);
    if (!resoudre(c, vm, moi, &etat)) return 0;
    propriete(c, vm, &etat, P_MOUVEMENT, &v);
    *mouvement = entier(&v);
    propriete(c, vm, &etat, P_CAMERA, &v);
    *camera = v.o[0] & 1;
    if ((*(const uint8_t *)sar_guest_ptr(moi + 0x4c) & 1) || *mouvement != 3 || *camera) return 0;
    moteur(c, F_PROPRIETAIRE, vm, NULL, &racine);   // le vaisseau d'un autre (Battle Mode) a aussi son réticule
    if (racine.o[16] != 0x10 || !(racine.o[8] | racine.o[9])) return 0;
    moteur(c, F_LOCAL, vm, &racine, &v);
    if (!(v.o[0] & 1)) return 0;
    float pas;
    moteur(c, F_TEMPS, vm, NULL, &v);
    memcpy(&pas, v.o, sizeof pas);
    return pas > 0;
}

// Où est à l'écran l'entité dont la référence est à `ref` ? De 0 à 1 depuis le coin haut gauche ; 0 si elle est
// derrière la caméra.
static int a_l_ecran(SarCpu *c, uint64_t vm, uint64_t moi, uint64_t ref, float p[3]) {
    Valeur entite, monde, args[6], ecran;
    p[0] = p[1] = p[2] = 0;
    memcpy(&entite, sar_guest_ptr(ref), sizeof entite);
    if (!resoudre(c, vm, moi, &entite) || entite.o[16] != 0x13) return 0;
    moteur(c, F_POSITION, vm, &entite, &monde);
    const uint32_t oui = 1;
    const float cadre[4] = {0, 0, 1, 1};
    args[0] = valeur(6, monde.o, 12);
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

// Le jeu vient de placer les deux cadres du réticule : le proche, grand (paramètre du script à +0x30), et le lointain,
// petit (+0x48). Le marqueur va sur le lointain, celui qu'on pose sur l'ennemi.
static void sur_reticule(SarCpu *c) {
    trouver_textes(c);
    uint64_t vm;
    const uint64_t moi = instance(c->x[0], &vm);
    api->call_original(c);
    if (!moi) return;
    uint64_t garde[31];
    memcpy(garde, c->x, sizeof garde);
    int mouvement, camera;
    const int pilote = il_pilote(c, vm, moi, &mouvement, &camera);
    const uint64_t t = maintenant_ms(), params = lire64(moi + 0x30);
    float loin[3] = {0};
    if (pilote) {
        atomic_store(&g_pilote_ms, t ? t : 1);
        if (params && a_l_ecran(c, vm, moi, params + 0x48, loin)) {
            uint64_t mot;
            memcpy(&mot, loin, sizeof mot);
            // L'image montrée a une étape de retard sur le script : sans cela le marqueur devance le réticule en virage.
            const uint64_t avant = atomic_exchange(&g_reticule_calcule, mot);
            atomic_store(&g_reticule, age(t, &g_reticule_ms) < 100 ? avant : mot);
            atomic_store(&g_reticule_ms, t ? t : 1);
        } else {
            atomic_store(&g_reticule_ms, 0);   // looping : le réticule sort de l'image
        }
    }
    if (g_trace) {
        static uint64_t dernier;
        static int avant = -1;
        const int etat = (*(const uint8_t *)sar_guest_ptr(moi + 0x4c) & 1) | camera << 1 | (mouvement & 255) << 2 | pilote << 10;
        if (t - dernier >= 500 || !dernier || etat != avant) {
            float pres[3] = {0};
            if (pilote && params) a_l_ecran(c, vm, moi, params + 0x30, pres);
            uint64_t image = 0;
            api->game_clock(&image, NULL);
            api->log("reticle %llx frame %llu at %llu ms: flying %d (hidden %d, movement %d, forced camera %d), far (%.4f, %.4f, %.1f), "
                     "near (%.4f, %.4f, %.1f)", (unsigned long long)moi, (unsigned long long)image, (unsigned long long)t, pilote, etat & 1,
                     mouvement, camera, loin[0], loin[1], loin[2], pres[0], pres[1], pres[2]);
            dernier = t, avant = etat;
        }
    }
    memcpy(c->x, garde, sizeof garde);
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

static void filtre(SarPad *p, void *user) {
    (void)user;
    if (p->player != 0) return;
    static uint64_t debut;      // le début des appuis du tir rapide
    static int etat;            // tir rapide : 0 bouton relâché, 1 il tire, 2 retenu jusqu'au relâchement
    static int sens;            // direction tenue du stick droit : 0 aucune, 1 haut, 2 bas, 3 gauche, 4 droite
    const uint64_t t = maintenant_ms();
    const int vol = en_vol(t), souris = a_la_souris();

    static const uint64_t boutons[] = {0, B(SAR_PAD_ZR), B(SAR_PAD_ZL), B(SAR_PAD_R), B(SAR_PAD_L), B(SAR_PAD_STICK_L),
                                       B(SAR_PAD_STICK_R), B(SAR_PAD_A)};
    const uint64_t bouton = souris ? 0 : boutons[reglage(R_TIR)];
    if (!(p->buttons & bouton)) {
        etat = 0;
    } else {
        // Un bouton qui tirait ne valide rien dans le menu qui suit : dès la pause, ou dès que le réticule ne donne plus
        // de nouvelles, plus aucun appui n'est envoyé tant qu'il reste tenu.
        if (etat && (p->buttons & B(SAR_PAD_PLUS))) etat = 2;
        const int frais = vol && age(t, &g_pilote_ms) < PERIME;
        if (!etat && frais && !(p->buttons & B(SAR_PAD_PLUS))) etat = 1, debut = t;   // (+ : il referme le menu)
        if (etat) p->buttons &= ~(bouton | (frais ? B(SAR_PAD_A) : 0));
        if (etat == 1 && frais) {
            // Le jeu tire à l'appui, puis toutes les 0,11 s (7 images) tant que le bouton reste tenu, trois fois au
            // plus ; un appui qui tient tout entier dans ces 0,11 s est perdu, et 0,33 s de suite chargent un tir.
            // Au plus vite : tenu 190 ms, relâché 44 ms (deux lectures de la manette au moins), deux tirs à chaque fois,
            // soit 8,55 par seconde.
            static const struct { unsigned periode, tenu; } cadences[] = {{200, 100}, {133, 67}, {234, 190}};   // ms
            const int k = reglage(R_CADENCE);
            if ((t - debut) % cadences[k].periode < cadences[k].tenu) p->buttons |= B(SAR_PAD_A);
        }
    }
    if (!vol) {   // menus, cinématiques : le reste de la manette tel quel
        sens = 0;
        return;
    }

    if (reglage(R_STICK_DROIT) && !souris) {
        static const uint64_t gestes[] = {0, B(SAR_PAD_X), B(SAR_PAD_B), B(SAR_PAD_DOWN), B(SAR_PAD_UP)};
        const int ax = abs(p->rx), ay = abs(p->ry), m = ax > ay ? ax : ay;
        const int avant = sens;
        if (m < 12000) sens = 0;                       // une direction prise reste, jusqu'au retour du stick
        else if (!sens && m > 18000) sens = ay >= ax ? (p->ry > 0 ? 1 : 2) : (p->rx < 0 ? 3 : 4);
        if (g_trace && sens != avant) api->log("right stick: move %d at %llu ms", sens, (unsigned long long)t);
        p->rx = p->ry = 0;
        p->buttons &= ~(0xFull << 20);                 // les directions du stick droit, dites aussi en boutons
        p->buttons |= gestes[sens];
    }

    static const float exposants[] = {0, 1.8f, 1.0f, 0.6f};
    const float e = exposants[reglage(R_COURBE)];
    if (e > 0 && (p->lx || p->ly)) courber(&p->lx, &p->ly, e, reglage(R_COURBE) == 3);
}

// -------------------------------------------------------------------------------------------------------------- les sons

#define HZ 48000
// Une onde rectangulaire, haute pendant `large` de sa période, sans composante continue
static float carre(float phase, float large) { return (phase - floorf(phase) < large ? 1.0f : -1.0f) - (2.0f * large - 1.0f); }

// Un coup : un « tic » de laser, une onde carrée qui descend, et un souffle très court à l'attaque
static int son_coup(float hauteur) {
    enum { N = HZ * 70 / 1000 };
    static float s[N];
    float phase = 0, doux = 0;
    uint32_t alea = 0x2A6F1Bu;
    for (int i = 0; i < N; i++) {
        const float t = (float)i / HZ;
        phase += (1150.0f + 1750.0f * expf(-t * 55.0f)) * hauteur / HZ;
        alea = alea * 1664525u + 1013904223u;
        const float souffle = ((float)(alea >> 16) / 32768.0f - 1.0f) * expf(-t * 900.0f);
        const float env = fminf(1, t * 2000.0f) * expf(-t * 62.0f) * fminf(1, (float)(N - i) / 200.0f);
        const float brut = carre(phase, 0.35f) * 0.55f * env + souffle * 0.45f;
        doux += (brut - doux) * 0.55f;   // le tranchant des ondes carrées, un peu adouci
        s[i] = doux * 0.62f;
    }
    return hud->sound_create(s, N, 1);
}
// Un ennemi abattu : deux notes montantes sur un coup sourd
static int son_abattu(void) {
    enum { N = HZ * 230 / 1000 };
    static float s[N];
    float phase = 0, grave = 0, doux = 0;
    for (int i = 0; i < N; i++) {
        const float t = (float)i / HZ, note = t < 0.055f ? 1174.66f : 1760.0f, t2 = t < 0.055f ? t : t - 0.055f;
        phase += note / HZ;
        grave += (55.0f + 130.0f * expf(-t * 28.0f)) / HZ;
        const float env = fminf(1, t2 * 1500.0f) * expf(-t2 * (t < 0.055f ? 12.0f : 22.0f)) * fminf(1, (float)(N - i) / 400.0f);
        const float brut = carre(phase, 0.25f) * 0.34f * env + sinf(6.2831853f * grave) * 0.55f * expf(-t * 20.0f) * fminf(1, t * 800.0f);
        doux += (brut - doux) * 0.6f;
        s[i] = doux * 0.8f;
    }
    return hud->sound_create(s, N, 1);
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

static void options(const SarUiBuilder *b, void *user) {
    (void)user;
    b->section(b, "Hit markers");
    bascule(b, R_MARQUEUR, "Hit marker", "Flashes a mark on the reticle when one of your shots does damage.");
    static const char *const styles[] = {"Arwing wings", "Lock-on corners", "Classic X"};
    static const char *const tailles[] = {"Small", "Normal", "Large"};
    const int jeu = ui->host == SAR_UI_HOST_GAME;   // l'écran de démarrage ne dessine pas les toiles
    choix(b, R_STYLE, "Style", jeu ? "The shape of the mark. The preview below plays at half speed." : "The shape of the mark. The game's own menu (F1 > Mods) shows a preview.", styles);
    choix(b, R_TAILLE, "Size", NULL, tailles);
    bascule(b, R_ABATTU, "Mark kills", "A bigger orange mark, with its own sound and a stronger kick, when an enemy goes down.");
    double vol = reglage(R_VOLUME);
    if (b->row_range(b, kReglages[R_VOLUME].cle, "Sound volume", "The sound of a hit and of a kill. 0: no sound.", 0, 100, 5, "%.0f %%", &vol))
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

    b->section(b, "Buttons on screen");
    static const char *const icones[] = {"Match my controller", "Nintendo Switch", "PlayStation", "Xbox", "As in the game"};
    choix(b, R_ICONES, "Button icons", "Match my controller: the button you really press, as your controller shows it, also after you remap it. "
          "Pick a brand if yours is taken for another. As in the game: the Switch's names, whatever your mapping. A text already on screen may keep its old icon until it is shown again.", icones);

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
        g_son_coup[0] = son_coup(1.0f), g_son_coup[1] = son_coup(1.06f), g_son_coup[2] = son_coup(0.95f);
        g_son_abattu = son_abattu();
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
    a->log("ready: hits %d, reticle and controls %d, kills %d, developer menu %d (%s), mouse controls %s, button icons %d", coups,
           reticule, touches, dev, reglage(R_DEV) ? "on" : "off", g_souris ? "on" : "off", icones);
    return 0;
}

SAR_PLUGIN_EXPORT int sar_ui_init(const SarUiApi *u, uint32_t version, const char **message) {
    (void)version, (void)message;
    ui = u;
    if (u->host == SAR_UI_HOST_LAUNCHER) lire_reglages(u->setting_get, u->ctx);   // le jeu les a déjà lus
    page_du_mod();
    return 0;
}
