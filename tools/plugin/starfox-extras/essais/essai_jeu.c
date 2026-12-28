// essai_jeu.c : le greffon entier, contre un faux jeu. Mêmes structures en mémoire (fiches, types, listes, boîtes, liens
// entre entités), mêmes appels ; les fonctions du moteur sont refaites ici en quelques lignes, d'après ce que les notes en
// disent. Il ne prouve donc pas que le jeu se comporte ainsi, mais que le greffon fait ce qu'il doit si c'est le cas.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_jeu essai_jeu.c -lm
//   ./essai_jeu [dossier où écrire des images de l'écran, en .ppm [1 à 4 : un quart des essais, pour les lancer ensemble]]
#define _GNU_SOURCE
static int g_suivre = 2;   // les essais du suivi, même si le greffon est construit pour seulement aider (1)
#define SUIVRE g_suivre
#include "../starfox_extras.c"

#include <stdarg.h>
#include <sys/mman.h>

static int g_faits, g_rates;
#define VOIR(ok, ...) do { g_faits++; if (!(ok)) { g_rates++; printf("RATÉ ligne %d : ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ------------------------------------------------------------------------------------------------------------ le faux jeu
#define MAIN_TAILLE 0xf200000ull
#define NB 700          // entités
static uint8_t *g_mem;  // main
static uint64_t g_ns = 5000000000ull;
typedef struct { V3 p, s; Q4 q; } Pose;
static Pose g_pose[NB];
static uint8_t *g_ents, *g_comps, *g_liens, *g_moteur, *g_appli, *g_vm;
static int g_nents, g_ncomps;
static int g_pause, g_etranger;       // le jeu est en pause ; l'arme n'est pas au joueur
static int g_autrui;                  // le réticule qui passe est celui d'un joueur d'une autre machine
static float g_camera_lacet;
static float g_vregs[32][4];
static uint32_t g_mots_tires;
static struct { uint64_t adresse; SarGuestFn fn; } g_rempl[48];
static int g_nrempl;
static SarPadFn g_filtre;
static void (*g_image[4])(SarCpu *, uint64_t, void *);
static int g_nimage;
static SarHudDrawFn g_dessin;
static int g_montre_ms, g_sons_joues, g_dernier_son, g_nsons;
static int g_recherches;

#define EC(a, t) (*(t *)(void *)(uintptr_t)(a))
static uint64_t adr(const void *p) { return (uint64_t)(uintptr_t)p; }
static int entite_n(uint64_t e) { return (int)((e - adr(g_ents)) / 0xb8); }

static int nouvelle_entite(V3 p) {
    const int i = g_nents++;
    uint8_t *e = g_ents + 0xb8 * i;
    EC(e + 0x50, int32_t) = 100 + i;
    EC(e + 0x70, uint64_t) = adr(calloc(32, 2));
    EC(g_liens + 16 * i + 0xa, uint16_t) = 0xffff, EC(g_liens + 16 * i + 0xc, uint16_t) = 0xffff;
    g_pose[i] = (Pose){p, v3(1, 1, 1), {0, 0, 0, 1}};
    return i;
}
static void enfant(int pere, int fils) {
    EC(g_liens + 16 * fils + 0xa, uint16_t) = EC(g_liens + 16 * pere + 0xc, uint16_t);
    EC(g_liens + 16 * pere + 0xc, uint16_t) = (uint16_t)fils;
}
static uint8_t *type_de(uint32_t nom, const char *texte, int n, const uint32_t *ancetres) {
    uint8_t *t = calloc(1, 0x140);
    uint32_t *l = calloc((size_t)n + 1, 4);
    l[0] = nom;
    for (int i = 0; i < n; i++) l[i + 1] = ancetres[i];
    if (strlen(texte) < 20) strcpy((char *)t + 0x14, texte);
    else t[0x13] = 0x40, EC(t + 0x18, uint64_t) = adr(strdup(texte));
    EC(t + 0x30, uint32_t) = nom, EC(t + 0x128, uint64_t) = adr(l), EC(t + 0x130, int32_t) = n + 1;
    return t;
}
// Un composant sur cette entité ; rend l'objet (sa fiche est à +8)
static int g_mondes;   // un niveau recommencé réutilise les mêmes places, jamais les mêmes numéros
static uint8_t *composant(int ent, uint8_t *type) {
    const int j = g_ncomps++;
    uint8_t *f = g_comps + 0x58 * j, *o = calloc(1, 0x1000), *e = g_ents + 0xb8 * ent;
    EC(o, uint64_t) = adr(type), EC(o + 8, uint64_t) = adr(f), EC(o + 0x14, uint16_t) = 0xc00;
    EC(o + 0x30, uint64_t) = adr(calloc(1, 0x400));
    EC(f, uint64_t) = adr(o), EC(f + 8, uint64_t) = adr(e), EC(f + 0x40, int32_t) = 1000 * g_mondes + j, EC(f + 0x44, int32_t) = -1;
    EC(EC(e + 0x70, uint64_t) + 2 * (uint64_t)EC(e + 0x78, int32_t)++, uint16_t) = (uint16_t)j;
    return o;
}
static uint64_t fiche(const uint8_t *o) { return EC(o + 8, uint64_t); }
static void refer(uint8_t *ou, const uint8_t *o) {   // une référence de composant
    EC(ou, uint64_t) = fiche(o), EC(ou + 8, int32_t) = EC(fiche(o) + 0x40, int32_t), ou[16] = 0x12;
}
static void refer_entite(uint8_t *ou, int i) {
    EC(ou, uint64_t) = adr(g_ents + 0xb8 * i), EC(ou + 8, int32_t) = EC(g_ents + 0xb8 * i + 0x50, int32_t), ou[16] = 0x13;
}
static void liste_de(uint8_t *o, uint32_t champ, int rang, int n, uint8_t genre, const void *valeurs) {   // rang : sa place dans l'objet
    uint8_t *v = calloc((size_t)n, 24);
    for (int i = 0; i < n; i++) {
        if (genre == 0x12) { if (((uint8_t *const *)valeurs)[i]) refer(v + 24 * i, ((uint8_t *const *)valeurs)[i]); }
        else memcpy(v + 24 * i, (const uint8_t *)valeurs + 4 * i, 4), v[24 * i + 16] = genre;
    }
    EC(o + champ, int16_t) = (int16_t)rang, o[champ + 0xa] = 3, o[champ + 0x10] = 0x14;
    uint8_t *tete = o + 0xc00 + rang * 0x18;
    EC(tete, uint64_t) = adr(v), EC(tete + 8, int32_t) = n;
}
static int *element_de(uint8_t *o, int rang, int i) { return &EC(EC(o + 0xc00 + rang * 0x18, uint64_t) + 24 * (uint64_t)i, int); }

static const uint32_t kPetit[] = {0x8ed78914, 0x8bea816f}, kBoss[] = {0x1c91c4bb, 0x8bea816f}, kEffet[] = {0xc5af6b08, 0x8bea816f}, kBase[] = {0x8bea816f};
static uint8_t *ennemi(uint32_t nom, const char *texte, V3 p, int boss) {
    uint8_t *o = composant(nouvelle_entite(p), type_de(nom, texte, boss == 2 ? 2 : 2, boss == 1 ? kBoss : boss == 2 ? kEffet : kPetit));
    EC(o + 0x3c, int32_t) = 2, o[0xf4] = 1;
    EC(o + 0x84, float) = -p.x, EC(o + 0x88, float) = -p.y, EC(o + 0x8c, float) = p.z, EC(o + 0xac, float) = 1;
    EC(o + (boss == 1 ? 0x35c : 0x348), int32_t) = 100;
    return o;
}
static uint8_t *motif(V3 p, int genre, float hauteur) {
    uint8_t *o = ennemi(0x80df952c, "enemy_small_patterned", p, 0);
    EC(o + 0x364, int32_t) = genre, EC(o + 0xa0, float) = hauteur;
    return o;
}
static uint8_t *boite(int ent, int numero, V3 decalage, V3 demi) {
    static uint8_t *t;
    if (!t) t = type_de(0xbc0506e9, "enemy_physics_box", 0, NULL);
    uint8_t *b = composant(ent, t);
    b[0x64] = 1;
    memcpy(b + 0xa0, &decalage, 12);
    const uint64_t k = EC(b + 0x30, uint64_t);
    EC(k + 0x258, int32_t) = numero, EC(k + 0x268, uint8_t) = 1, memcpy((void *)(uintptr_t)(k + 0x228), &demi, 12), EC(k + 0x238, uint8_t) = 6;
    return b;
}

static uint8_t *g_reticule_o, *g_vaisseau_o, *g_etat_o, *g_entree_o, *g_combat_o, *g_arme_o;
static int g_ent_vaisseau, g_ent_pres, g_ent_loin;
static uint64_t g_ctx;   // *x0 = vm

static V3 ligne_du_vaisseau(void) {
    const float l = (EC(g_vaisseau_o + 0x1b0, float) + EC(g_etat_o + 0x1b0, float)) / DEG, t = (EC(g_vaisseau_o + 0x1ac, float) + EC(g_etat_o + 0x1ac, float)) / DEG;
    return v3(cosf(t) * cosf(l), cosf(t) * sinf(l), sinf(t));
}
static void placer_reticule(void) {
    const V3 p = g_pose[g_ent_vaisseau].p, d = ligne_du_vaisseau();
    memcpy(g_vaisseau_o + 0x1cc, &p, 12);
    g_pose[g_ent_pres].p = plus(p, fois(d, 1200)), g_pose[g_ent_loin].p = plus(p, fois(d, 2400));
}
// Des murs (des boîtes), que les rayons du moteur rencontrent
static struct { V3 a, b; } g_murs[8];
static int g_nmurs, g_rayons, g_physique_prete;
static uint64_t g_physique;   // la physique, que le jeu ne montre qu'une fois l'étape finie : lue trop tôt, elle est vide
static uint64_t g_ressources[2][8];   // ce que désignent les constantes d'un rayon : masque, groupe
static int g_corps;                 // les rayons rencontrent aussi les boîtes des ennemis
static uint64_t g_touche[4];        // ce que désigne la réponse d'un rayon : le point touché, le composant
static int heurter(V3 de, V3 a, V3 *ou, uint64_t *qui) {   // le premier mur entre ces deux points
    *qui = 0;
    const float o[3] = {de.x, de.y, de.z}, d[3] = {a.x - de.x, a.y - de.y, a.z - de.z};
    float pres = 2;
    for (int m = 0; m < g_nmurs + (g_corps ? g_ncomps : 0); m++) {
        V3 x, y;
        uint64_t lui = 0;
        if (m < g_nmurs) x = g_murs[m].a, y = g_murs[m].b;
        else {
            lui = adr(g_comps + 0x58 * (m - g_nmurs));
            const uint64_t o = EC(lui, uint64_t), k = EC(o + 0x30, uint64_t);
            if (EC(EC(o, uint64_t) + 0x30, uint32_t) != 0xbc0506e9 || EC(lui + 0x44, int32_t) != -1) continue;
            V3 demi;
            memcpy(&demi, (void *)(uintptr_t)(k + 0x228), 12), memcpy(&x, (void *)(uintptr_t)(o + 0xa0), 12);
            const V3 milieu = plus(g_pose[entite_n(EC(lui + 8, uint64_t))].p, x);
            x = moins(milieu, demi), y = plus(milieu, demi);
        }
        const float bas[3] = {x.x, x.y, x.z}, haut[3] = {y.x, y.y, y.z};
        float t0 = 0, t1 = 1;
        for (int i = 0; i < 3; i++) {
            if (fabsf(d[i]) < 1e-6f) { if (o[i] < bas[i] || o[i] > haut[i]) t0 = 2; continue; }
            const float u = (bas[i] - o[i]) / d[i], v = (haut[i] - o[i]) / d[i];
            t0 = fmaxf(t0, fminf(u, v)), t1 = fminf(t1, fmaxf(u, v));
        }
        if (t0 <= t1 && t0 > 0 && t0 < pres) pres = t0, *qui = lui;
    }
    if (pres > 1) return 0;
    *ou = plus(de, fois(moins(a, de), pres));
    return 1;
}
static void nouveau_monde(void) {
    g_nents = g_ncomps = g_nmurs = 0, g_mondes++;
    memset(g_ents, 0, 0xb8 * NB), memset(g_comps, 0, 0x58 * NB);
    g_ent_vaisseau = nouvelle_entite(v3(0, 0, 0)), g_ent_pres = nouvelle_entite(v3(1200, 0, 0)), g_ent_loin = nouvelle_entite(v3(2400, 0, 0));
    uint8_t *t = type_de(1, "script", 0, NULL);
    g_etat_o = composant(g_ent_vaisseau, type_de(TYPE_ARWING, "arwing_state", 0, NULL)), g_entree_o = composant(g_ent_vaisseau, t), g_combat_o = composant(g_ent_vaisseau, t);
    g_vaisseau_o = composant(g_ent_vaisseau, t), g_reticule_o = composant(g_ent_loin, t), g_arme_o = composant(g_ent_vaisseau, t);
    EC(g_etat_o + 0x38, int32_t) = 3;
    refer(g_vaisseau_o + 0xa0, g_etat_o), refer(g_vaisseau_o + 0xd0, g_entree_o), refer(g_vaisseau_o + 0x100, g_combat_o);
    refer(g_reticule_o + 0x50, g_vaisseau_o);
    uint8_t *params = calloc(1, 0x100);
    refer_entite(params + 0x30, g_ent_pres), refer_entite(params + 0x48, g_ent_loin);
    EC(g_reticule_o + 0x30, uint64_t) = adr(params);
    EC(g_combat_o + 0xe8, int32_t) = -1, g_combat_o[0xf0] = 0x12;
    const uint64_t k = EC(g_combat_o + 0x30, uint64_t);   // les constantes de ses rayons
    EC(k + 0x2e8, uint64_t) = adr(g_ressources[0]), EC(k + 0x2f8, uint8_t) = 0x11, EC(k + 0x300, uint64_t) = adr(g_ressources[1]), EC(k + 0x310, uint8_t) = 0x11;
    placer_reticule();
}

// Les fonctions du moteur, par adresse
static void rendre_valeur(SarCpu *c, uint8_t type, const void *o, size_t n) {
    const Valeur v = valeur(type, o, n);
    if (c->x[8]) memcpy((void *)(uintptr_t)c->x[8], &v, sizeof v);
}
static uint64_t instance_courante(void) { return EC(g_vm + 0x18, uint64_t); }
static int entite_arg(uint64_t a) {   // la première valeur, ou l'entité du script
    if (a && EC(a, uint64_t)) return entite_n(EC(a, uint64_t));
    return entite_n(EC(EC(instance_courante() + 8, uint64_t) + 8, uint64_t));
}
static uint64_t vivant(uint64_t v) {
    const uint64_t f = EC(v, uint64_t);
    return f && EC(f + 0x40, int32_t) == EC(v + 8, int32_t) && EC(f + 0x44, int32_t) == -1 ? f : 0;
}
static const struct { uint32_t cle, ou; uint8_t type, n; } kEcrits[] = {   // les propriétés que le greffon écrit
    {0xa0e837, 0x120, 5, 8}, {0xa0e036, 0x118, 5, 8}, {0x240a80f, 0xe0, 0x12, 24}, {0x601c07, 0x54, 3, 1}, {0xc0a016, 0xd8, 6, 12}, {0x602510, 0x5d, 3, 1}, {0x201004, 0x48, 1, 4},
    {0x231056, 0x348, 1, 4}, {0x202409, 0x5c, 1, 4}, {0x22f44f, 0x32c, 1, 4}, {0x24c0b8, 0x4f8, 1, 4}, {0x24c4b9, 0x4fc, 1, 4}, {0x8458a2, 0x490, 4, 4},   // casse
    {0x2400801, 0x40, 0x12, 24}, {0x800000, 0x38, 4, 4}, {0xc02003, 0x200, 6, 12},
    {0x609d2b, 0xd5, 3, 1}, {0x60a02e, 0xd8, 3, 1}, {0x60a735, 0xdf, 3, 1},    // film
    {0x22f04e, 0x328, 1, 4}, {0x23245b, 0x35c, 1, 4}, {0x236c6d, 0x3a4, 1, 4}};   // vrille
static struct { uint64_t ou; uint8_t oui; } g_attend[64];   // les booléens écrits par un script pour un autre : comme dans le jeu, vus à la phase suivante
static int g_differe, g_nattend;
static int (*g_autre_appel)(SarCpu *, uint64_t);   // les fonctions que seul un autre programme d'essai connaît
static uint32_t champ_ecrit(uint64_t cle) {
    for (size_t i = 0; i < sizeof kEcrits / sizeof *kEcrits; i++)
        if (kEcrits[i].cle == cle) return (uint32_t)i;
    return UINT32_MAX;
}
// Ce qu'un script écrit reste d'abord dans une copie : le moteur la voit aussitôt, l'objet n'est à jour qu'à la phase suivante
static struct { uint64_t cam; Q4 q; V3 o; } g_copie;   // de la caméra du cockpit
static inline void valider(void) {
    if (g_copie.cam) memcpy((void *)(uintptr_t)(g_copie.cam + 0x18c), &g_copie.q, 16), memcpy((void *)(uintptr_t)(g_copie.cam + 0xa8), &g_copie.o, 12);
    g_copie.cam = 0;
}
// Les fonctions des scripts : leur premier argument est l'adresse d'un mot qui contient la machine
static int g_panneau[10];                // ce que le greffon a demandé en dernier : -1 rien, 0 caché, 1 montré (9 : le deuxième du même nom que le 8)
static int g_demandes;                   // combien de fois
static struct { uint64_t modele; int n, effaces; char dits[32][64]; float valeurs[32][2]; } g_lumieres[4];   // par modèle, depuis le dernier effacement
static int g_nlumieres, g_original_vu;   // l'original est passé (depuis que l'on a remis à 0)
static int lumieres_de(uint64_t modele) {
    for (int i = 0; i < g_nlumieres; i++)
        if (g_lumieres[i].modele == modele) return i;
    if (g_nlumieres == 4) g_nlumieres = 0;
    memset(&g_lumieres[g_nlumieres], 0, sizeof *g_lumieres), g_lumieres[g_nlumieres].modele = modele;
    return g_nlumieres++;
}
static void salir(SarCpu *c) { for (int i = 1; i < 19; i++) c->x[i] = 0xdead0000u + (uint64_t)i; c->x[30] = 0xdead; g_vregs[0][0] = 77; }
static uint64_t f_call(SarCpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; i++) c->x[i] = va_arg(ap, uint64_t);
    va_end(ap);
    const uint64_t f = fn - g_main, a0 = c->x[0], a1 = c->x[1];
    uint64_t rend = 0;
    if (f == kFonctions[F_POSITION].adresse) rendre_valeur(c, 6, &g_pose[entite_arg(a1)].p, 12);
    else if (f == kFonctions[F_ROTATION].adresse) rendre_valeur(c, 7, &g_pose[entite_arg(a1)].q, 16);
    else if (f == kFonctions[F_ECHELLE].adresse) rendre_valeur(c, 6, &g_pose[entite_arg(a1)].s, 12);
    else if (f == kFonctions[F_JOUEUR].adresse) { const uint64_t u[2] = {0, 1}; rendre_valeur(c, 0x10, u, 16); }
    else if (f == kFonctions[F_PROPRIETAIRE].adresse) { const uint64_t u[2] = {0, instance_courante() == adr(g_arme_o) && g_etranger ? 0 : 1}; rendre_valeur(c, 0x10, u, 16); }
    else if (f == kFonctions[F_LOCAL].adresse) { const int oui = !g_autrui; rendre_valeur(c, 3, &oui, 4); }
    else if (f == kFonctions[F_TEMPS].adresse) { const float t = g_pause ? 0 : 1 / 60.0f; rendre_valeur(c, 4, &t, 4); }
    else if (f == kFonctions[F_ECRAN].adresse) {   // une caméra derrière le vaisseau, 60 degrés de haut, image 21:9
        V3 p;
        memcpy(&p, (void *)(uintptr_t)a1, 12);
        const V3 o = plus(g_pose[g_ent_vaisseau].p, v3(-600, 0, 150)), d = moins(p, o);
        const float a = -g_camera_lacet / DEG, x = d.x * cosf(a) - d.y * sinf(a), y = d.x * sinf(a) + d.y * cosf(a), k = 0.5f / tanf(30 / DEG);
        float e[3] = {0.5f - k * y / x / (21 / 9.0f), 0.5f - k * d.z / x, x};
        if (x <= 1) e[0] = e[1] = 0, e[2] = x;
        e[0] = borne(e[0], 0, 1), e[1] = borne(e[1], 0, 1);
        rendre_valeur(c, 6, e, 12);
    } else if (f == kFonctions[F_PROPRIETE].adresse) {
        const uint64_t v = vivant(a1), o = v ? EC(v, uint64_t) : 0;
        const uint64_t cle = c->x[3];
        VOIR(o != 0, "propriété %llx d'un composant mort", (unsigned long long)cle);
        if (cle == 0x240680b) memcpy((void *)(uintptr_t)c->x[8], (void *)(uintptr_t)(o + 0xa0), 24);
        else if (cle == 0x200000) rendre_valeur(c, 1, &EC(o + 0x38, int32_t), 4);
        else if (cle == 0x60a735) rendre_valeur(c, 3, &EC(o + 0xdf, uint8_t), 1);
        else if (cle == 0x20340d) rendre_valeur(c, 1, &EC(o + 0x6c, int32_t), 4);
        else if (cle == 0xa0e036) rendre_valeur(c, 5, &EC(o + 0x118, float), 8);
        else if (cle == 0xa0e837) rendre_valeur(c, 5, &EC(o + 0x120, float), 8);
        else if (cle == 0x601c07) rendre_valeur(c, 3, &EC(o + 0x54, uint8_t), 1);
        else if (cle == 0xe15426) rendre_valeur(c, 7, g_copie.cam == o ? (void *)&g_copie.q : (void *)&EC(o + 0x18c, float), 16);
        else if (cle == 0xc07010) rendre_valeur(c, 6, g_copie.cam == o ? (void *)&g_copie.o : (void *)&EC(o + 0xa8, float), 12);
        else VOIR(0, "propriété inconnue %llx", (unsigned long long)cle);
    } else if (f == kFonctions[F_COMPOSANT].adresse) rend = vivant(a0);
    else if (f == kFonctions[F_REQUETE].adresse) {
        g_recherches++;
        const uint32_t veut = EC(a0 + 0x18, uint32_t);
        VOIR((!EC(a0, uint64_t) || EC(a0, uint64_t) == adr(g_vm)) && EC(a0 + 8, uint64_t) == adr(g_moteur) && (veut != 0x8bea816f || !strcmp((char *)(uintptr_t)EC(a0 + 0x10, uint64_t), "enemy_base.vscript")), "requête %x : %llx %llx « %.20s »", veut, (unsigned long long)EC(a0, uint64_t), (unsigned long long)EC(a0 + 8, uint64_t), (char *)(uintptr_t)EC(a0 + 0x10, uint64_t));
        VOIR(veut == 0x8bea816f || veut == 0xfcf971ba || veut == 0x1efc502d || veut == 0x2adc600c || veut == TYPE_JAUGES || veut == TYPE_FLOU || veut == TYPE_ANIMATION, "requête d'un type inconnu : %x", veut);
        for (int j = 0; j < g_ncomps; j++) {
            const uint64_t fi = adr(g_comps + 0x58 * j), o = EC(fi, uint64_t);
            const uint64_t t = EC(o, uint64_t), l = EC(t + 0x128, uint64_t);
            int est = 0;
            for (int i = 0; i < EC(t + 0x130, int32_t); i++) est |= EC(l + 4 * (uint64_t)i, uint32_t) == veut;
            if (EC(fi + 0x44, int32_t) != -1 || !est) continue;
            if (EC(a0 + 0x20, uint64_t) && strcmp((char *)(uintptr_t)EC(a0 + 0x20, uint64_t), (char *)o + 0x60)) continue;   // ceux de ce nom
            if ((int)rend < EC(a0 + 0x68, int32_t)) EC(EC(a0 + 0x60, uint64_t) + 8 * rend, uint64_t) = fi;
            rend++;
        }
    } else if (f == kFonctions[F_ECRIRE].adresse) {
        const uint64_t v = vivant(a1), o = v ? EC(v, uint64_t) : 0;
        const uint32_t e = champ_ecrit(c->x[3]);
        VOIR(o && e != UINT32_MAX && a0 == adr(g_vm), "écriture de %llx", (unsigned long long)c->x[3]);
        if (o && e != UINT32_MAX) {
            VOIR(EC(c->x[4] + 16, uint8_t) == kEcrits[e].type, "type %d écrit dans %x", EC(c->x[4] + 16, uint8_t), kEcrits[e].cle);
            if (g_differe && kEcrits[e].type == 3 && g_nattend < 64) {
                g_attend[g_nattend].ou = o + kEcrits[e].ou, g_attend[g_nattend++].oui = EC(c->x[4], uint8_t);
            } else memcpy((void *)(uintptr_t)(o + kEcrits[e].ou), (void *)(uintptr_t)c->x[4], kEcrits[e].n);
        }
    } else if (f == kFonctions[F_EVENEMENT].adresse && EC(a1, uint64_t) != g_main + CACHER_JAUGES) {
        const uint64_t v = vivant(a1 + 24), l = EC(a1 + 48, uint64_t);
        VOIR(a0 == adr(g_vm) && EC(a1 + 16, uint8_t) == 0xf && !strcmp((char *)(uintptr_t)EC(a1, uint64_t), "show_panel") && EC(a1 + 40, uint8_t) == 0x12 && v &&
             EC(a1 + 64, uint8_t) == 0x15 && EC(l + 8, int32_t) == 1 && EC(l + 12, int32_t) == -16 && EC(a1 + 88, uint8_t) == 3 && !EC(a1 + 72, uint8_t), "événement mal fait");
        if (v) {
            uint8_t *o = (uint8_t *)(uintptr_t)EC(v, uint64_t);
            const uint64_t oui = EC(l, uint64_t);
            const int quel = EC(o + 0x5c, int32_t);
            VOIR(EC(EC(o, uint64_t) + 0x30, uint32_t) == 0x1efc502d && EC(oui + 16, uint8_t) == 3 && (quel == 0 || quel == 6 || quel == 8 || quel == 9), "panneau %d", quel);
            if (quel >= 0 && quel < 10) g_panneau[quel] = EC(oui, uint8_t) & 1, o[0x55] = !(EC(oui, uint8_t) & 1), g_demandes += quel != 9;
        }
    } else if (f == kFonctions[F_LUMIERE].adresse || f == kFonctions[F_LUMIERE_CORPS].adresse) {
        VOIR(EC(a0, uint64_t) == adr(g_vm) && EC(a1 + 16, uint8_t) == 0xf && EC(a1 + 40, uint8_t) == 0xf && (EC(a1 + 64, uint8_t) == 4 || EC(a1 + 64, uint8_t) == 5 || EC(a1 + 64, uint8_t) == 6), "arguments d'une lumière");
        VOIR(EC(EC(instance_courante(), uint64_t) + 0x30, uint32_t) == (f == kFonctions[F_LUMIERE].adresse ? 0xc0c4b17u : 0xa4714du) && g_original_vu, "sur le mauvais modèle, ou avant lui");
        char mot[64];
        snprintf(mot, sizeof mot, "%s %s", (char *)(uintptr_t)EC(a1, uint64_t), (char *)(uintptr_t)EC(a1 + 24, uint64_t));
        const int m = lumieres_de(instance_courante());
        int k = 0;
        while (k < g_lumieres[m].n && strcmp(g_lumieres[m].dits[k], mot)) k++;
        VOIR(k < 32, "trop de lumières");
        if (k < 32) memcpy(g_lumieres[m].dits[k], mot, sizeof mot), memcpy(g_lumieres[m].valeurs[k], (void *)(uintptr_t)(a1 + 48), 8), g_lumieres[m].n = k < g_lumieres[m].n ? g_lumieres[m].n : k + 1;
    } else if (f == kFonctions[F_SANS_LUMIERE].adresse || f == kFonctions[F_SANS_LUMIERE_CORPS].adresse) {
        VOIR(EC(a0, uint64_t) == adr(g_vm) && !g_original_vu, "effacer : avant l'original");
        const int m = lumieres_de(instance_courante());
        g_lumieres[m].n = 0, g_lumieres[m].effaces++;
    } else if (f == kFonctions[F_PHYSIQUE].adresse) {
        g_physique_prete = 1, EC(g_appli + 0x9f0, uint64_t) = g_physique;
    } else if (f == kFonctions[F_RAYON].adresse) {
        V3 de, a, ou;
        memcpy(&de, (void *)(uintptr_t)a1, 12), memcpy(&a, (void *)(uintptr_t)(a1 + 24), 12);
        g_rayons++;
        VOIR(a0 == adr(g_vm) && g_physique_prete && fini(de) && fini(a), "rayon : physique %d", g_physique_prete);
        VOIR(EC(a1 + 16, uint8_t) == 6 && EC(a1 + 40, uint8_t) == 6 && EC(EC(a1 + 48, uint64_t) + 0x28, uint32_t) == 0x50 && EC(a1 + 64, uint8_t) == 0x11 && EC(EC(a1 + 72, uint64_t) + 0x28, uint32_t) == 0x20 && EC(a1 + 88, uint8_t) == 0x11 &&
             !EC(a1 + 96, uint8_t) && EC(a1 + 112, uint8_t) == 3 && !EC(a1 + 120, uint8_t) && EC(a1 + 136, uint8_t) == 3 && !EC(a1 + 144, uint8_t) && EC(a1 + 160, uint8_t) == 3, "arguments d'un rayon");
        uint64_t r[2] = {0, 1};
        if (heurter(de, a, &ou, &g_touche[2])) memcpy(g_touche, &ou, 12), r[0] = adr(g_touche);
        rendre_valeur(c, 0x11, r, 16);
    } else if (f == kFonctions[F_RAYON_OU].adresse) {
        VOIR(EC(a1, uint64_t) == adr(g_touche) && EC(a1 + 16, uint8_t) == 0x11, "réponse d'un rayon");
        rendre_valeur(c, 6, g_touche, 12);
    } else if (f == kFonctions[F_RAYON_QUI].adresse) {
        VOIR(EC(a1, uint64_t) == adr(g_touche) && EC(a1 + 16, uint8_t) == 0x11, "réponse d'un rayon");
        rendre_valeur(c, 0x12, &g_touche[2], 12);
    } else if (f == kFonctions[F_VARIABLE].adresse) {
        VOIR(a0 == EC(g_appli + 0xa20, uint64_t) && !strcmp((char *)(uintptr_t)a1, "sim.speed_factor"), "variable");
        VOIR(g_vregs[0][0] >= 0.1f && g_vregs[0][0] <= 1, "vitesse %f", g_vregs[0][0]);
        EC(g_appli + 0x148c, float) = g_vregs[0][0];
    } else if (g_autre_appel && g_autre_appel(c, f)) {   // casse, vrille
    } else VOIR(0, "appel de main+0x%llx", (unsigned long long)f);
    salir(c);
    return c->x[0] = rend;
}

static SarCpu g_avant_original;   // les registres vus par la fonction d'origine
static uint64_t g_ici;
static Valeur g_tir[4];
static void (*g_origine)(SarCpu *);
static uint64_t f_original(SarCpu *c) {
    g_avant_original = *c, g_original_vu = 1;
    if (g_origine) g_origine(c);
    return c->x[0];
}
static void f_log(const char *f, ...) {
    if (!getenv("ESSAI_JOURNAL")) return;
    va_list ap;
    va_start(ap, f);
    vprintf(f, ap), printf("\n");
    va_end(ap);
}
static const char *g_reglages_texte[64][2];
static int g_nreglages;
static int f_setting_get(const char *k, char *out, size_t cap) {
    for (int i = 0; i < g_nreglages; i++)
        if (!strcmp(g_reglages_texte[i][0], k)) return snprintf(out, cap, "%s", g_reglages_texte[i][1]), 1;
    return 0;
}
static const char *f_cfg(const char *n) { return !strcmp(n, "RECOMP_EXTRAS_LOG") ? "1" : NULL; }
static uint64_t f_base(const char *m) { return !strcmp(m, "main") ? adr(g_mem) : 0; }
static uint64_t f_symbole(const char *n) { (void)n; return 0; }
static int f_remplacer(uint64_t a, SarGuestFn fn) { g_rempl[g_nrempl].adresse = a, g_rempl[g_nrempl++].fn = fn; return 1; }
static int f_remplacer_nom(const char *n, SarGuestFn fn) { (void)n, (void)fn; return 1; }
static void f_horloge(uint64_t *i, uint64_t *ns) { if (i) *i = g_ns / 16666667; if (ns) *ns = g_ns; }
static int f_filtre(SarPadFn f, void *u) { (void)u; g_filtre = f; return 1; }
static int f_image(void (*cb)(SarCpu *, uint64_t, void *), void *u) { (void)u; g_image[g_nimage++] = cb; return 1; }
static int f_accroche(uint64_t a) { return a == g_main + kFonctions[F_EFFETS].adresse; }
static int f_vget(const SarCpu *c, int n, void *o) { (void)c; memcpy(o, g_vregs[n], 16); return 1; }
static int f_vset(SarCpu *c, int n, const void *o) { (void)c; memcpy(g_vregs[n], o, 16); return 1; }
static void h_dessin(SarHudDrawFn f, void *u) { (void)u; g_dessin = f; }
static void h_montrer(int ms) { if (ms > g_montre_ms) g_montre_ms = ms; }
static void h_secouer(float a, float b, int ms) { (void)a, (void)b, (void)ms; }
static int h_son(const float *s, uint32_t n, uint32_t ch) {
    (void)ch;
    float m = 0;
    for (uint32_t i = 0; i < n; i++) { VOIR(isfinite(s[i]), "son"); m = fmaxf(m, fabsf(s[i])); }
    VOIR(m > 0.1f && m <= 1 && fabsf(s[n - 1]) < 0.01f, "crête %f, fin %f", m, s[n - 1]);
    return ++g_nsons;
}
static int h_jouer(int s, float v, float p) { (void)v, (void)p; g_dernier_son = s, g_sons_joues++; return 1; }
static void h_bandes(int b) { (void)b; }
static int h_variable(const char *a, const char *b) { (void)a, (void)b; return 1; }
static const SarHudApi g_hud_api = {.size = offsetof(SarHudApi, game_file), .version = 1, .on_draw = h_dessin, .show = h_montrer, .rumble = h_secouer, .sound_create = h_son,
                                    .sound_play = h_jouer, .cutscene_bars = h_bandes, .engine_variable = h_variable};
static const void *f_extension(const char *n, uint32_t v) { (void)v; return !strcmp(n, "hud") ? &g_hud_api : NULL; }
static SarPluginApi g_api = {.size = sizeof(SarPluginApi), .version = 1, .game_version = "2.0.0", .log = f_log, .cfg_get = f_cfg, .guest_symbol = f_symbole, .module_base = f_base,
                             .override_symbol = f_remplacer_nom, .override_address = f_remplacer, .call = f_call, .call_original = f_original, .setting_get = f_setting_get,
                             .game_clock = f_horloge, .is_hooked = f_accroche, .input_filter = f_filtre, .on_guest_frame = f_image, .extension = f_extension, .vreg_get = f_vget, .vreg_set = f_vset};

// Le jeu appelle un gestionnaire : par le remplacement s'il y en a un
static void appeler(int f, const uint8_t *script, uint64_t x1, void (*origine)(SarCpu *)) {
    SarCpu c;
    for (int i = 0; i < 31; i++) c.x[i] = 0xaaaa0000u + (uint64_t)i;
    c.x[0] = adr(&g_ctx), c.x[1] = x1, c.sp = 0;
    c.pc = g_ici = fonction(f);
    EC(g_vm + 0x18, uint64_t) = adr(script);
    g_origine = origine, g_original_vu = 0;
    const SarCpu avant = c;
    for (int i = g_nrempl - 1; i >= 0; i--)
        if (g_rempl[i].adresse == g_ici) {
            g_rempl[i].fn(&c);
            for (int k = 0; k < 31; k++)
                VOIR(g_avant_original.x[k] == avant.x[k] || (k == 1 && x1 && f >= F_LASER && f < F_FIN_VISEE), "main+0x%x : x%d perdu avant l'original (%llx)", kFonctions[f].adresse, k, (unsigned long long)g_avant_original.x[k]);
            return;
        }
    if (origine) origine(&c);
}

// L'Arwing sur ses rails, d'après les notes (voir essai_visee.c)
static float g_vitesse = 1200;
static int g_couloir;   // le jeu retient le vaisseau au bord de son couloir
static void original_vol(SarCpu *c) {
    (void)c;
    if (g_pause || EC(g_etat_o + 0x38, int32_t) != 3) return;
    const float X = EC(g_entree_o + 0x120, float), Y = EC(g_entree_o + 0x124, float), dt = 1 / 60.0f;
    float *t = &EC(g_vaisseau_o + 0x1ac, float), *l = &EC(g_vaisseau_o + 0x1b0, float);
    *l += 30 * dt * borne(0.1f * (-0.68f * X - *l), -2.3f, 2.3f), *t += 30 * dt * borne(0.1f * (-0.68f * Y - *t), -2.3f, 2.3f);
    const V3 d = ligne_du_vaisseau();
    V3 *p = &g_pose[g_ent_vaisseau].p;
    *p = plus(*p, fois(v3(d.x, 1.4f * d.y, 1.4f * d.z), g_vitesse * dt));
    if (g_couloir) p->y = borne(p->y, -700, 700), p->z = borne(p->z, -612, 612);
    memcpy(g_etat_o + 0x190, &(V3){p->x, 0, 0}, 12);
    placer_reticule();
}
static float g_stick[2];
static int g_genre = F_VOL_ARWING;
static void (*g_autre_etape)(void);   // celle d'un autre programme d'essai, qui a plus de choses à faire passer
static void etape(void) {   // une étape du jeu : les commandes, le vaisseau, le réticule
    if (g_autre_etape) { g_autre_etape(); return; }
    for (int i = 0; i < 2 && !g_pause; i++) {
        float *m = &EC(g_entree_o + 0x118 + 4 * i, float);
        *m += 0.2f * (g_stick[i] - *m);
        EC(g_entree_o + 0x120 + 4 * i, float) = borne(*m * 60, -60, 60);
    }
    g_physique_prete = 0, EC(g_appli + 0x9f0, uint64_t) = 0;
    appeler(g_genre, g_vaisseau_o, 0, original_vol);
    appeler(F_RETICULE, g_reticule_o, 0, NULL);
}
static void image(void) {
    SarCpu c = {{0}};
    for (int i = 0; i < 31; i++) c.x[i] = 5000 + (uint64_t)i;
    g_vregs[0][0] = 3.5f;
    for (int i = 0; i < g_nimage; i++) g_image[i](&c, g_ns / 16666667, NULL);
    for (int i = 0; i < 31; i++) VOIR(c.x[i] == 5000 + (uint64_t)i, "on_guest_frame : x%d perdu", i);
    VOIR(g_vregs[0][0] == 3.5f, "on_guest_frame : v0 perdu");
}
// Le temps passe : la manette 60 fois par seconde (svc_hid.cpp), des images à 165 Hz, des étapes à 60 Hz fois la vitesse du jeu
typedef struct { uint64_t boutons; int rx, ry, lx, ly; } Mains;
static uint64_t g_vus, g_tous;      // ce que le jeu a vu : maintenant ; au moins une fois
static int g_appuis_a;              // combien de fois A a été appuyé
static double g_reste;
static int g_etapes;
static void passer(int ms, Mains m) {
    static int pousse;   // sinon, le stick gauche est celui que l'essai a posé dans g_stick
    static uint64_t pad, img;
    const uint64_t fin = g_ns + (uint64_t)ms * 1000000u;
    g_tous = 0;
    while (g_ns < fin) {
        if (g_ns >= pad) {
            SarPad p = {.size = sizeof p, .buttons = m.boutons, .lx = m.lx, .ly = m.ly, .rx = m.rx, .ry = m.ry};
            g_filtre(&p, NULL);
            if (m.lx || m.ly || pousse) g_stick[0] = (float)p.lx / 32767, g_stick[1] = (float)-p.ly / 32767, pousse = m.lx || m.ly;
            if ((p.buttons & B(SAR_PAD_A)) && !(g_vus & B(SAR_PAD_A))) g_appuis_a++;
            g_vus = p.buttons, g_tous |= p.buttons, pad = g_ns + 16667000;
        }
        if (g_ns >= img) image(), img = g_ns + 6060606;
        g_reste += 0.001 * 60 * EC(g_appli + 0x148c, float);
        if (g_reste >= 1) g_reste -= 1, etape(), g_etapes++;
        g_ns += 1000000;
    }
}
static void regler(int r, int v) { atomic_store(&g_reglage[r], v); }
static Verrou verrou(void) { Vise s; LIRE(s, g_vise); return s.v; }
static uint64_t rec_vise(void) { const Verrou v = verrou(); return v.actif ? v.cle.rec : 0; }

// ------------------------------------------------------------------------------------------------------------- un écran
#define LARGE 1720
#define HAUT 720
static uint8_t g_pix[HAUT][LARGE][3];
static int g_formes, g_points;
static void d_plein(const SarHudCanvas *c, const float *xy, int n, uint32_t col) {
    (void)c;
    g_formes++, g_points += n;
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        VOIR(isfinite(xy[2 * i]) && isfinite(xy[2 * i + 1]) && fabsf(xy[2 * i]) < 1e5f && fabsf(xy[2 * i + 1]) < 1e5f, "forme à (%f, %f)", xy[2 * i], xy[2 * i + 1]);
        y0 = fminf(y0, xy[2 * i + 1]), y1 = fmaxf(y1, xy[2 * i + 1]);
    }
    const float a = (float)(col >> 24) / 255;
    for (int y = (int)borne(y0, 0, HAUT - 1); y <= (int)borne(y1, 0, HAUT - 1); y++) {
        float g = 1e9f, d = -1e9f;
        const float Y = (float)y + 0.5f;
        for (int i = 0; i < n; i++) {
            const float *p = xy + 2 * i, *q = xy + 2 * ((i + 1) % n);
            if ((p[1] <= Y) == (q[1] <= Y)) continue;
            const float x = p[0] + (Y - p[1]) / (q[1] - p[1]) * (q[0] - p[0]);
            g = fminf(g, x), d = fmaxf(d, x);
        }
        for (int x = (int)ceilf(borne(g - 0.5f, 0, LARGE)); x < LARGE && (float)x + 0.5f <= d; x++)
            for (int k = 0; k < 3; k++) g_pix[y][x][k] = (uint8_t)((float)g_pix[y][x][k] * (1 - a) + (float)(col >> (8 * k) & 255) * a);
    }
}
static const char *g_dossier;
static void peindre(const char *nom) {
    for (int y = 0; y < HAUT; y++)
        for (int x = 0; x < LARGE; x++) g_pix[y][x][0] = (uint8_t)(70 + 60 * y / HAUT), g_pix[y][x][1] = (uint8_t)(95 + 50 * y / HAUT), g_pix[y][x][2] = (uint8_t)(140 - 40 * y / HAUT);
    g_formes = g_points = 0;
    const SarHudCanvas c = {.size = sizeof c, .width = LARGE, .height = HAUT, .scale = HAUT / 1080.0f, .dt = 0.006f, .fill = d_plein};
    if (g_montre_ms > 0) {
        // le réticule du jeu et les ennemis, pour juger des places
        for (int i = 3; i < g_nents; i++) {
            SarCpu k = {{0}};
            float e[3];
            if (projeter(&k, adr(g_vm), g_pose[i].p, e)) {
                const float x = e[0] * LARGE, y = e[1] * HAUT, r = fmaxf(3, 40 * HAUT * 0.87f / e[2]), f[8] = {x - r, y - r, x + r, y - r, x + r, y + r, x - r, y + r};
                d_plein(&c, f, 4, 0xFF303848u);
            }
        }
        g_formes = g_points = 0;
        g_dessin(&c, NULL);
    }
    VOIR(g_formes <= 1024 && g_points <= 16384, "%s : %d formes, %d points", nom, g_formes, g_points);
    if (!g_dossier) return;
    char chemin[512];
    snprintf(chemin, sizeof chemin, "%s/%s.ppm", g_dossier, nom);
    FILE *f = fopen(chemin, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", LARGE, HAUT);
    fwrite(g_pix, 1, sizeof g_pix, f);
    fclose(f);
}

// --------------------------------------------------------------------------------------------------------------- les essais

static const Mains kRien = {0};
static void remettre(void) {
    for (int r = 0; r < R_NB; r++) regler(r, kReglages[r].defaut);
    nouveau_monde();
    g_pause = g_etranger = 0, g_stick[0] = g_stick[1] = 0, g_camera_lacet = 0, g_vitesse = 1200;
    passer(1500, kRien);
    g_pose[g_ent_vaisseau].p = v3(0, 0, 0), placer_reticule();
    passer(50, kRien);
    g_montre_ms = 0;
}
static Q4 q_vers(V3 d) {   // l'avant est -x : le plus court chemin de (-1, 0, 0) à d
    d = unitaire(d);
    Q4 q = {0, d.z, -d.y, 1 - d.x};
    const float n = sqrtf(q.y * q.y + q.z * q.z + q.w * q.w);
    return n < 1e-4f ? (Q4){0, 0, 1, 0} : (Q4){0, q.y / n, q.z / n, q.w / n};
}
static void original_tir(SarCpu *c) { memcpy(g_tir, (void *)(uintptr_t)c->x[1], sizeof g_tir); }
static float tirer(int f, V3 d) {   // rend l'angle entre le tir parti et la cible verrouillée
    static Valeur args[4];
    const V3 p = plus(g_pose[g_ent_vaisseau].p, fois(d, 66));
    const Q4 q = q_vers(d);
    const int avance = 0;
    args[0] = valeur_cible(NULL), args[1] = valeur(6, &p, 12), args[2] = valeur(7, &q, 16), args[3] = valeur(1, &avance, 4);
    const Valeur avant[4] = {args[0], args[1], args[2], args[3]};
    appeler(f, g_arme_o, adr(args), original_tir);
    VOIR(!memcmp(avant, args, sizeof avant), "les arguments du jeu ont été modifiés sur place");
    Q4 r;
    memcpy(&r, g_tir[2].o, 16);
    return ecart_angle(q_avant(r), moins(verrou().p, p));
}

static void essai_eteint(void) {
    remettre();
    motif(v3(3000, 200, 0), 1, 1);
    const int recherches = g_recherches;
    passer(500, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)});
    VOIR(g_tous == (B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)), "tout éteint : le jeu garde ses boutons, %llx", (unsigned long long)g_tous);
    VOIR(!rec_vise() && g_recherches == recherches && EC(g_appli + 0x148c, float) == 1, "tout éteint : rien ne tourne");
    VOIR(tirer(F_LASER, v3(1, 0, 0)) > 0 && !memcmp(g_tir[0].o, valeur_cible(NULL).o, 24), "tout éteint : tir intact");
    VOIR(g_montre_ms == 0, "tout éteint : rien à l'écran");
}

static void essai_verrou(void) {
    remettre();
    regler(R_VERROU, 1);
    g_vitesse = 0;
    uint8_t *a = motif(v3(3500, 420, 80), 1, 1), *b = motif(v3(3000, -700, 0), 1, 1);
    motif(v3(1500, 20, 0), 40, 1);                                  // le gestionnaire d'événements
    uint8_t *ami = motif(v3(1800, 0, 0), 1, 1);
    ami[0x496] = 1;
    uint8_t *dort = motif(v3(1900, 0, 0), 1, 1);
    EC(dort + 0x3c, int32_t) = 0;
    ennemi(0x12345678, "enemy_effect_x", v3(1700, 0, 0), 2);        // une explosion
    ennemi(0x11111111, "scenery", v3(1600, 0, 0), 0);               // un décor : pas de hauteur de visée
    passer(300, kRien);
    VOIR(!rec_vise(), "sans le bouton, rien");
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    g_dernier_son = 0;
    passer(60, tenu);
    VOIR(rec_vise() == fiche(a), "le plus proche du réticule est verrouillé");
    VOIR(g_dernier_son == g_son_visee[SON_VERROU], "le son du verrouillage");
    VOIR(!(g_tous & B(SAR_PAD_ZL)), "le jeu ne voit pas le bouton");
    peindre("1-verrou");
    passer(600, tenu);
    const V3 p = g_pose[g_ent_vaisseau].p;
    float e = ecart_angle(moins(verrou().p, p), ligne_du_vaisseau());
    VOIR(e < 1.5f || SUIVRE != SEUL, "le vaisseau l'a suivie : %f degrés", e);
    VOIR(fabsf(verrou().p.z - 81) < 0.5f, "la hauteur de visée compte : %f", verrou().p.z);
    peindre("2-suivi");
    // une autre cible, d'un coup de stick à droite ; ni demi-tour ni looping
    passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = 30000});
    VOIR(rec_vise() == fiche(b), "la voisine de droite");
    VOIR(!(g_tous & (B(SAR_PAD_UP) | B(SAR_PAD_DOWN) | B(SAR_PAD_X) | B(SAR_PAD_B))), "sans figure : %llx", (unsigned long long)g_tous);
    // relâcher ZL, le stick encore penché : toujours pas de looping
    passer(300, (Mains){.rx = 30000});
    VOIR(!rec_vise() && !(g_tous & (B(SAR_PAD_UP) | B(SAR_PAD_DOWN))), "lâchée en plein geste : %llx", (unsigned long long)g_tous);
    passer(50, kRien);
    passer(100, (Mains){.rx = 30000});
    VOIR(g_tous & B(SAR_PAD_UP), "sans cible, à droite : looping");
    passer(50, kRien);
    // propulsion et frein marchent pendant le verrouillage
    passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .ry = 30000});
    VOIR(rec_vise() && (g_tous & B(SAR_PAD_X)), "propulsion pendant le verrouillage");
    passer(50, tenu);
    passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .ry = -30000});
    VOIR(rec_vise() && (g_tous & B(SAR_PAD_B)), "frein pendant le verrouillage");
    // le joueur tire de l'autre côté : c'est lui qui conduit
    passer(300, tenu);
    const float avant = EC(g_vaisseau_o + 0x1b0, float);
    g_stick[0] = avant > 0 ? 1 : -1;
    passer(2000, tenu);
    VOIR(fabsf(EC(g_vaisseau_o + 0x1b0, float) + g_stick[0] * 40.8f) < 3, "stick à fond : %f degrés", EC(g_vaisseau_o + 0x1b0, float));
    g_stick[0] = 0;
    // abattue : la suivante
    passer(400, tenu);
    const uint64_t prise = rec_vise();
    EC(prise + 0x44, int32_t) = 0;
    passer(400, tenu);
    VOIR(rec_vise() && rec_vise() != prise, "abattue : une autre est prise");
    // un menu s'ouvre, le bouton tenu : il reste caché jusqu'à ce qu'on le lâche
    g_pause = 1;
    passer(600, tenu);
    VOIR(!(g_tous & B(SAR_PAD_ZL)), "en pause, encore tenu : caché");
    g_montre_ms = 1;
    peindre("3-pause");
    VOIR(g_formes == 0, "en pause : rien à l'écran (%d formes)", g_formes);
    passer(50, kRien);
    passer(50, tenu);
    VOIR(g_tous & B(SAR_PAD_ZL), "en pause, appuyé de nouveau : rendu au jeu");
    g_pause = 0;
    passer(50, kRien);
    // un appui sur deux
    regler(R_VERROU, 2);
    passer(50, tenu), passer(500, kRien);
    VOIR(rec_vise(), "mis d'un appui");
    passer(50, tenu), passer(200, kRien);
    VOIR(!rec_vise(), "ôté d'un appui");
}

// Un mur entre le vaisseau et une cible
static void mur(V3 a, V3 b) { g_murs[g_nmurs].a = a, g_murs[g_nmurs++].b = b; }
static void essai_vue(void) {
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    uint8_t *derriere = motif(v3(4000, 60, 0), 1, 1), *devant = motif(v3(3500, 900, 0), 1, 1), *droite = motif(v3(3500, -900, 0), 1, 1);
    mur(v3(2000, -200, -900), v3(2200, 200, 900));
    passer(60, tenu);
    VOIR(rec_vise() == fiche(devant) || rec_vise() == fiche(droite), "derrière un mur : pas prise, même en plein dans le réticule");
    // d'un coup de stick, puis d'un autre : jamais celle qui est cachée
    for (int i = 0; i < 6; i++) {
        passer(60, (Mains){.boutons = B(SAR_PAD_ZL), .rx = i & 1 ? -30000 : 30000});
        VOIR(rec_vise() && rec_vise() != fiche(derriere), "coup de stick %d : elle est cachée", i);
        passer(60, tenu);
    }
    passer(50, kRien);
    // le mur n'est plus là : la meilleure
    g_nmurs = 0;
    EC(fiche(devant) + 0x44, int32_t) = 0;
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    uint8_t *a = motif(v3(4000, 500, 0), 1, 1), *b = motif(v3(4300, -800, 0), 1, 1);
    passer(900, tenu);
    VOIR(rec_vise() == fiche(a), "en vue : prise");
    Vise s;
    LIRE(s, g_vise);
    VOIR(s.atteint, "en vue, à portée : orange");
    // un pilier passe : le verrou tient, sans mener le vaisseau dedans, et les tirs partent droit
    mur(v3(1500, -3000, -3000), v3(1600, 400, 3000));
    EC(g_vaisseau_o + 0x1b0, float) = 0, EC(g_entree_o + 0x118, float) = 0;
    placer_reticule();
    mur(v3(1500, 0, -3000), v3(1600, 700, 3000));
    passer(400, tenu);
    LIRE(s, g_vise);
    VOIR(rec_vise() == fiche(a) && s.v.cachee > 6 && !s.atteint, "un pilier passe : toujours prise (%d étapes), et jaune", s.v.cachee);
    const float l = EC(g_vaisseau_o + 0x1b0, float);
    passer(150, tenu);
    const float cap = EC(g_vaisseau_o + 0x1b0, float);
    VOIR(EC(g_entree_o + 0x120, float) == 0 || fabsf(cap) <= fabsf(l) + 1 || 1500 * 1.4f * tanf(cap / DEG) > 790, "le vaisseau ne va pas dans le pilier, ou passe à côté : %f puis %f", l, cap);
    g_nmurs = 0;
    passer(200, tenu);
    LIRE(s, g_vise);
    VOIR(rec_vise() == fiche(a) && !s.v.cachee, "il est passé : toujours la même");
    // caché pour de bon : l'autre
    mur(v3(1500, 100, -3000), v3(1600, 3000, 3000));
    passer(1600, tenu);
    VOIR(rec_vise() == fiche(b), "cachée depuis longtemps : l'autre est prise (%llx, a %llx, b %llx ; lacet %f, cachée %d, hors %d)", (unsigned long long)rec_vise(), (unsigned long long)fiche(a), (unsigned long long)fiche(b), EC(g_vaisseau_o + 0x1b0, float), verrou().cachee, verrou().hors);
    mur(v3(1500, -3000, -3000), v3(1600, 100, 3000));
    passer(1100, tenu);
    VOIR(!rec_vise(), "toutes cachées : plus rien");
    g_nmurs = 0;
    passer(300, tenu);
    VOIR(rec_vise(), "de nouveau en vue : reprise");
    // une arche : la cible se voit au travers, mais une aile toucherait le pilier de droite
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    a = motif(v3(4000, 700, 0), 1, 1);
    passer(300, tenu);
    LIRE(s, g_vise);
    VOIR(rec_vise() == fiche(a) && !s.voie.barre && fabsf(EC(g_vaisseau_o + 0x1b0, float)) > 1, "la voie est libre : suivie");
    mur(v3(900, 200, -3000), v3(1000, 3000, 3000));
    passer(200, tenu);
    LIRE(s, g_vise);
    VOIR(rec_vise() == fiche(a) && !s.v.cachee && s.voie.barre, "un pilier sur le chemin d'une aile : barré");
    VOIR(s.voie.detour, "il passe à côté");
    // de tous les côtés : il ne suit plus
    mur(v3(900, -3000, 160), v3(1000, 3000, 3000)), mur(v3(900, -3000, -3000), v3(1000, 3000, -160)), mur(v3(900, -3000, -3000), v3(1000, 60, 3000));
    passer(400, tenu);
    LIRE(s, g_vise);
    const float tourne = EC(g_entree_o + 0x120, float);
    VOIR(rec_vise() == fiche(a) && !s.voie.detour && fabsf(tourne) < 1, "toujours prise, mais le vaisseau n'est plus mené : %f", tourne);
    g_nmurs = 0;
    passer(800, tenu);
    LIRE(s, g_vise);
    VOIR(rec_vise() == fiche(a) && !s.voie.barre, "la voie est libre de nouveau");
    // les rayons rencontrent aussi le corps des ennemis : le sien ne cache rien, même grand, et ne barre que de près
    for (int demi = 100; demi <= 900; demi += 400)
        for (float loin2 = 1300; loin2 < 3000; loin2 += 300) {
            remettre();
            g_vitesse = 0, g_corps = 1;
            regler(R_VERROU, 1);
            a = motif(v3(loin2 + (float)demi, 500, 0), 1, 1);
            boite(entite_n(EC(fiche(a) + 8, uint64_t)), 0, v3(0, 0, 0), v3((float)demi, (float)demi, (float)demi));
            passer(700, tenu);
            LIRE(s, g_vise);
            VOIR(rec_vise() == fiche(a) && !s.v.cachee && (!s.voie.barre || loin2 < 2000), "son propre corps (%d, à %.0f) : cachée %d, barré %d", demi, loin2, s.v.cachee, s.voie.barre);
            // un autre ennemi devant : il cache, et se contourne
            uint8_t *m = motif(v3(700, 700 * 1.4f * 500 / (loin2 + (float)demi), 0), 97, 0);
            boite(entite_n(EC(fiche(m) + 8, uint64_t)), 0, v3(0, 0, 0), v3(60, 60, 60));
            passer(300, tenu);
            LIRE(s, g_vise);
            VOIR(s.voie.barre, "un astéroïde devant : barré");
        }
    g_corps = 0;
    // un mur là quand on lâche, parti quand on redemande : ce qui a été vu avant ne compte plus
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    a = motif(v3(4000, 60, 0), 1, 1), motif(v3(3500, 1200, 0), 1, 1);
    for (int i = 0; i < 8; i++) {
        mur(v3(2000, -200, -900), v3(2200, 200, 900));
        passer(100 + 37 * i, tenu), passer(300, kRien);
        VOIR(rec_vise() == 0, "lâchée");
        g_nmurs = 0;
        EC(g_vaisseau_o + 0x1b0, float) = 0, EC(g_entree_o + 0x118, float) = 0, placer_reticule();
        passer(40, tenu);
        VOIR(rec_vise() == fiche(a), "le mur n'est plus là : celle du milieu (%d)", i);
        passer(300, kRien);
        EC(g_vaisseau_o + 0x1b0, float) = 0, EC(g_entree_o + 0x118, float) = 0, placer_reticule();
    }
    // les constantes du jeu ne sont pas là : comme avant, sans rayon
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    a = motif(v3(4000, 60, 0), 1, 1);
    mur(v3(2000, -200, -900), v3(2200, 200, 900));
    EC(EC(g_combat_o + 0x30, uint64_t) + 0x2f8, uint8_t) = 0;
    const int avant = g_rayons;
    passer(100, tenu);
    VOIR(rec_vise() == fiche(a) && g_rayons == avant, "pas de rayon possible : prise quand même");
    EC(g_vaisseau_o + 0x1b0, float) = 0, EC(g_entree_o + 0x118, float) = 0, g_pose[entite_n(EC(fiche(a) + 8, uint64_t))].p.y = 700;
    passer(600, tenu);
    VOIR(rec_vise() == fiche(a) && fabsf(EC(g_entree_o + 0x120, float)) < 0.01f, "mais le vaisseau n'est pas mené à l'aveugle : %f", EC(g_entree_o + 0x120, float));
    // des astéroïdes ne sont pas des ennemis
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    motif(v3(3000, 500, 0), 61, 1), motif(v3(3000, -500, 0), 62, 1), a = motif(v3(5000, 1200, 0), 1, 1);
    passer(300, tenu);
    VOIR(rec_vise() == fiche(a), "un ennemi, plutôt que des astéroïdes");
    // tout est caché, toujours : les rayons ne disent rien de bon, on s'en passe
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    mur(v3(100, -9000, -9000), v3(150, 9000, 9000));
    for (int i = 0; i < 5; i++) motif(v3(3000 + 50 * (float)i, 120 * (float)i - 300, 0), 1, 1);
    passer(8000, tenu);
    VOIR(rec_vise() && g_vues.sans, "tout serait caché : les rayons sont laissés de côté");
    // un boss n'est jamais caché par lui-même, et une porte n'est pas un ennemi
    remettre();
    g_vitesse = 0;
    regler(R_VERROU, 1);
    uint8_t *porte = ennemi(0x269a3f45, "cn_open", v3(4000, 0, -160), 0);
    uint8_t *loin = motif(v3(4500, 800, 0), 1, 1);
    passer(900, tenu);
    VOIR(rec_vise() == fiche(loin), "un ennemi passe avant une porte");
    EC(fiche(loin) + 0x44, int32_t) = 0;
    passer(700, tenu);
    VOIR(!rec_vise(), "abattu : pas la porte");
    passer(100, kRien);
    EC(g_vaisseau_o + 0x1b0, float) = 0, EC(g_entree_o + 0x118, float) = 0;
    placer_reticule();
    passer(100, tenu);
    VOIR(rec_vise() == fiche(porte), "la porte, si le joueur la vise");
    remettre();
}
// Une cible qui fuit en zigzag à travers des astéroïdes : combien en touche-t-on, selon que le vaisseau suit sans rien
// éviter (0), suit en évitant (1), va tout droit (2) ? Un joueur la poursuit au stick, en évitant ce qu'il voit venir ou en
// fonçant : seul (3, 5), ou aidé (4, 6).
typedef struct { int ent; V3 demi, v; int touche; uint8_t *o; } Caillou;
static void piloter(const Caillou *r, int n, V3 cible, int evite) {   // ce qu'il voit a 180 ms ; il dose par crans, son pouce prend un instant
    static float vu[11][2];
    static int k;
    const V3 s = g_pose[g_ent_vaisseau].p, a = ligne_du_vaisseau(), d = moins(cible, s), va = v3(a.x * g_vitesse, 1.4f * a.y * g_vitesse, 1.4f * a.z * g_vitesse);
    float *q = vu[k++ % 11], x = q[0], y = q[1];
    q[0] = -replier(lacet_de(d) - lacet_de(a)), q[1] = -(tangage_de(d) - tangage_de(a));
    const float err = sqrtf(q[0] * q[0] + q[1] * q[1]), cran_ = err > 12 ? 1 : err > 5 ? 0.6f : err > 2 ? 0.3f : 0.15f;
    q[0] *= err > 0 ? cran_ / err : 0, q[1] *= err > 0 ? cran_ / err : 0;
    for (int i = 0; i < n && evite; i++) {
        const V3 e = moins(g_pose[r[i].ent].p, s), v = moins(r[i].v, va);
        const float tt = -scalaire(e, v) / fmaxf(scalaire(v, v), 1);
        if (tt < 0.1f || tt > 1) continue;
        const V3 p = plus(e, fois(v, tt));   // où elle passe
        if (fabsf(p.y) > r[i].demi.y + 110 || fabsf(p.z) > r[i].demi.z + 90) continue;
        const float m = fmaxf(sqrtf(p.y * p.y + p.z * p.z), 1);
        q[0] = p.y / m, q[1] = p.z / m;   // à fond, de l'autre côté
        break;
    }
    g_stick[0] += 0.35f * (x - g_stick[0]), g_stick[1] += 0.35f * (y - g_stick[1]);
}
static int g_fuyard = -1;
static uint8_t *g_fuyard_o;
static double g_ecart_somme;
static int g_ecart_n;
static int traverser(int graine, int comment, int combien, float mobiles) {
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    static Caillou roches[200];
    remettre();
    if (comment > 2) g_suivre = AIDE;
    srand((unsigned)graine);
    regler(R_VERROU, 1), regler(R_SUIVI, comment == 2 || comment == 3 || comment == 5 ? 0 : 60);
    g_fuyard_o = motif(v3(3000, 0, 0), 1, 1), g_fuyard = g_nents - 1;
    for (int i = 0; i < combien; i++) {
        V3 p = v3(2500 + (float)(rand() % 36000), (float)(rand() % 2400 - 1200), (float)(rand() % 1400 - 700));
        const float d = 50 + (float)(rand() % 130);
        roches[i].v = fois(v3((float)(rand() % 200 - 100), (float)(rand() % 200 - 100), (float)(rand() % 200 - 100)), mobiles / 100);
        p = moins(p, fois(roches[i].v, p.x / 1200));   // sur la route quand le vaisseau y arrive
        roches[i].o = motif(p, 97, 0), roches[i].ent = g_nents - 1, roches[i].demi = v3(d, d, d), roches[i].touche = 0;
        boite(roches[i].ent, 0, v3(0, 0, 0), roches[i].demi);
        if (!comment) roches[i].o[0xf4] = 0;   // invisibles pour le mod
    }
    int touches = 0;
    g_ecart_somme = 0, g_ecart_n = 0;
    for (int e = 0; e < 1800; e++) {
        const V3 s = g_pose[g_ent_vaisseau].p;
        const float t = (float)e / 60;
        const V3 f = v3(s.x + 3200, 900 * sinf(0.55f * t + (float)graine), 450 * sinf(0.8f * t));
        g_pose[g_fuyard].p = f;
        EC(g_fuyard_o + 0x84, float) = -f.x, EC(g_fuyard_o + 0x88, float) = -f.y, EC(g_fuyard_o + 0x8c, float) = f.z;
        for (int i = 0; i < combien; i++) {
            V3 *p = &g_pose[roches[i].ent].p;
            *p = plus(*p, fois(roches[i].v, 1 / 60.0f));
            EC(roches[i].o + 0x84, float) = -p->x, EC(roches[i].o + 0x88, float) = -p->y, EC(roches[i].o + 0x8c, float) = p->z;
            const V3 d = moins(s, *p);
            if (!roches[i].touche && fabsf(d.x) < roches[i].demi.x + 50 && fabsf(d.y) < roches[i].demi.y + 50 && fabsf(d.z) < roches[i].demi.z + 30) roches[i].touche = 1, touches++;
        }
        if (comment > 2) piloter(roches, combien, f, comment < 5);
        passer(17, tenu);
        const Verrou v = verrou();
        if (v.actif) g_ecart_somme += v.angle, g_ecart_n++;
    }
    regler(R_SUIVI, 60), g_suivre = SEUL;
    return touches;
}
// Un canyon, son sol, des arches ; la cible file de l'un à l'autre bord, au ras des parois ou du sol, à cette distance.
static void essai_canyon(void) {
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    for (int cas = 0; cas < 12; cas++) {
        remettre();
        regler(R_VERROU, 1);
        const float loin = cas % 3 == 0 ? 950 : cas % 3 == 1 ? 1700 : 3200;
        g_fuyard_o = motif(v3(loin, 0, 0), 1, 1), g_fuyard = g_nents - 1;
        mur(v3(-9000, 420, -5000), v3(90000, 3000, 5000)), mur(v3(-9000, -3000, -5000), v3(90000, -420, 5000)), mur(v3(-9000, -3000, -5000), v3(90000, 3000, -300));
        if (cas >= 6)   // des piliers et une arche
            mur(v3(6000, 60, -300), v3(6300, 420, 5000)), mur(v3(14000, -420, -300), v3(14300, -60, 5000)), mur(v3(22000, -420, 160), v3(22400, 420, 5000)), mur(v3(29000, 100, -300), v3(29300, 420, 5000));
        float bord = 0, bas = 0;
        int dedans = 0, menees = 0, lachee = 0, contact = 0, seul = 0;   // lâchée depuis une seconde : le joueur est seul à mener
        for (int e = 0; e < 1800; e++) {
            const V3 s = g_pose[g_ent_vaisseau].p;
            const float t = (float)e / 60;
            const V3 f = v3(s.x + loin, 390 * sinf(1.1f * t + (float)cas), -120 + 150 * sinf(0.7f * t));
            g_pose[g_fuyard].p = f;
            EC(g_fuyard_o + 0x84, float) = -f.x, EC(g_fuyard_o + 0x88, float) = -f.y, EC(g_fuyard_o + 0x8c, float) = f.z;
            bord = fmaxf(bord, fabsf(s.y)), bas = fminf(bas, s.z);
            const int avant = contact;
            if (!avant) seul = lachee >= 60;
            lachee = verrou().actif ? 0 : lachee + 1, contact = 0;
            for (int m = 0; m < g_nmurs; m++)
                contact |= s.x > g_murs[m].a.x - 40 && s.x < g_murs[m].b.x + 40 && s.y > g_murs[m].a.y - 40 && s.y < g_murs[m].b.y + 40 && s.z > g_murs[m].a.z - 20 && s.z < g_murs[m].b.z + 20;
            dedans += contact && !seul;
            passer(17, tenu);
            if (getenv("CANYON") && atoi(getenv("CANYON")) == cas && e % 6 == 0) {
                Vise q;
                LIRE(q, g_vise);
                printf("%5d x %.0f y %.0f z %.0f lacet %.1f cible y %.0f z %.0f barre %d detour %d cachée %d actif %d stick %.0f %.0f\n", e, s.x, s.y, s.z, EC(g_vaisseau_o + 0x1b0, float), f.y, f.z, q.voie.barre, q.voie.detour, q.v.cachee, q.v.actif, EC(g_entree_o + 0x120, float), EC(g_entree_o + 0x124, float));
            }
            menees += fabsf(EC(g_entree_o + 0x120, float)) > 1;
        }
        printf("canyon %d (cible à %.0f) : jusqu'à %.0f du milieu (paroi à 420), au plus bas %.0f (sol à -300), %d étapes dans un mur, mené %d %% du temps\n", cas, loin, bord, bas, dedans, menees / 18);
        VOIR(!dedans, "canyon %d : dans un mur pendant %d étapes", cas, dedans);
    }
    remettre();
}
static void essai_champ(void) {
    for (int mobiles = 0; mobiles <= 300; mobiles += 300) {
        int total[3] = {0};
        double ecart[3] = {0};
        for (int graine = 1; graine <= 12; graine++)
            for (int k = 0; k < 3; k++) total[k] += traverser(graine, k, 150, (float)mobiles), ecart[k] += g_ecart_n ? g_ecart_somme / g_ecart_n : 90;
        printf("astéroïdes (vitesse %d) : %d touchés en suivant sans éviter, %d en suivant, %d tout droit ; écart moyen %.1f, %.1f, %.1f degrés\n", mobiles, total[0], total[1], total[2],
               ecart[0] / 12, ecart[1] / 12, ecart[2] / 12);
        int joueur[4] = {0};
        double loin[4] = {0};
        for (int graine = 1; graine <= 12; graine++)
            for (int k = 0; k < 4; k++) joueur[k] += traverser(graine, 3 + k, 150, (float)mobiles), loin[k] += g_ecart_n ? g_ecart_somme / g_ecart_n : 90;
        printf("  un joueur qui les évite : %d touchés, %d avec l'aide ; qui fonce : %d, %d avec l'aide ; écart moyen %.1f, %.1f ; %.1f, %.1f degrés\n", joueur[0], joueur[1], joueur[2], joueur[3],
               loin[0] / 12, loin[1] / 12, loin[2] / 12, loin[3] / 12);
        // douze vols, c'est peu : sur 160, l'aide en touche un cinquième de moins à celui qui évite, autant à celui qui fonce
        VOIR((joueur[1] + joueur[3]) * 100 <= (joueur[0] + joueur[2]) * 115 + 500 && loin[1] < 0.85 * loin[0] && loin[3] < 0.85 * loin[2], "l'aide mène dans les roches, ou n'aide pas");
        VOIR(total[1] * 3 <= total[0] && total[1] <= total[2], "éviter : %d au lieu de %d (%d tout droit)", total[1], total[0], total[2]);
    }
    remettre();
}
// Un vol de `ms` avec la gâchette tenue : combien de ces boîtes le vaisseau touche-t-il ? suit : la cible garde ses distances
typedef struct { uint8_t *o; V3 demi, v; int touche; } Roche;
static Roche un_rocher(V3 p, float d, V3 v) {
    const Roche r = {motif(p, 97, 0), v3(d, d, d), v, 0};
    boite(entite_n(EC(fiche(r.o) + 8, uint64_t)), 0, v3(0, 0, 0), r.demi);
    return r;
}
static void deplacer(uint8_t *o, V3 p) {
    g_pose[entite_n(EC(fiche(o) + 8, uint64_t))].p = p;
    EC(o + 0x84, float) = -p.x, EC(o + 0x88, float) = -p.y, EC(o + 0x8c, float) = p.z;
}
static uint64_t g_tenus = B(SAR_PAD_ZL);
static int voler(int ms, Roche *r, int n, uint8_t *suit, V3 ou) {
    int touches = 0;
    for (int t = 0; t < ms; t += 17) {
        const V3 s = g_pose[g_ent_vaisseau].p;
        if (suit) deplacer(suit, v3(s.x + ou.x, ou.y, ou.z));
        for (int i = 0; i < n; i++) {
            const V3 p = plus(g_pose[entite_n(EC(fiche(r[i].o) + 8, uint64_t))].p, fois(r[i].v, 1 / 60.0f)), d = moins(s, p);
            deplacer(r[i].o, p);
            if (!r[i].touche && fabsf(d.x) < r[i].demi.x + 50 && fabsf(d.y) < r[i].demi.y + 50 && fabsf(d.z) < r[i].demi.z + 30) r[i].touche = 1, touches++;
        }
        passer(17, (Mains){.boutons = g_tenus});
    }
    return touches;
}
static void scene(float vitesse) { remettre(), g_vitesse = vitesse, regler(R_VERROU, 1); }
static int barree(int ms) {
    Vise s;
    passer(ms, (Mains){.boutons = B(SAR_PAD_ZL)});
    LIRE(s, g_vise);
    return s.voie.barre;
}
static void essai_obstacles(void) {
    // à côté de la cible, là où il passerait pour ne pas foncer dedans
    for (int i = 0; i < 24; i++) {
        const float x = 4700 + 300 * (float)(i % 3), e = (const float[]){200, -200, 260, -260}[i / 3 % 4];
        scene(1200);
        motif(v3(5000, 0, 0), 1, 1);
        Roche r = un_rocher(i < 12 ? v3(x, 0, e) : v3(x, e, 0), 60, v3(0, 0, 0));
        VOIR(!voler(5200, &r, 1, NULL, v3(0, 0, 0)), "une roche à côté de la cible (%d) : touchée", i);
    }
    // la cible elle-même, de toutes les tailles, immobile ou qui vient droit sur lui
    for (int i = 0; i < 30; i++) {
        const float d = (const float[]){60, 120, 250, 400, 600}[i % 5], vite = i / 5 % 2 ? -500 : 0, y = 300 * (float)(i / 10);
        scene(1200);
        Roche r = {motif(v3(7000, y, 0), 1, 1), v3(d, d, d), v3(vite, 0, 0), 0};
        boite(entite_n(EC(fiche(r.o) + 8, uint64_t)), 0, v3(0, 0, 0), r.demi);
        const int touche = voler(7000, &r, 1, NULL, v3(0, 0, 0));
        VOIR(!touche, "la cible elle-même (%.0f, vitesse %.0f, de côté %.0f) : touchée", d, vite, y);
    }
    // une grosse roche en plein milieu
    for (int d = 300; d <= 900; d += 200) {
        scene(1200);
        uint8_t *a = motif(v3(3500, 0, 0), 1, 1);
        Roche r = un_rocher(v3(6000 + (float)d, (float)(d > 500 ? d - 400 : 0), 0), (float)d, v3(0, 0, 0));   // de quoi passer, dans son couloir
        VOIR(!voler(7000, &r, 1, a, v3(3500, 0, 0)), "une roche de %d : touchée", d);
    }
    // au bord de son couloir, il glisse le long
    g_couloir = 1;
    for (int i = 0; i < 6; i++) {
        scene(1200);
        const float y = i < 3 ? 1500 : 2000;
        uint8_t *a = motif(v3(3500, y, 0), 1, 1);
        Roche r = un_rocher(v3(6000, 600 + 100 * (float)(i % 3), 0), 60, v3(0, 0, 0));
        VOIR(!voler(6000, &r, 1, a, v3(3500, y, 0)), "une roche au bord du couloir (%d) : touchée", i);
    }
    g_couloir = 0;
    // une mine devant, la dernière d'une longue liste
    for (int n = 0; n <= 300; n += 100) {
        scene(0);
        motif(v3(4000, 0, 0), 1, 1);
        for (int i = 0; i < n; i++) un_rocher(v3(200 + 1100 * (float)i / 300, i & 1 ? 1100 : -1100, 0), 60, v3(0, 0, 0));
        un_rocher(v3(800, 0, 0), 60, v3(0, 0, 0));
        VOIR(barree(500), "une mine devant, parmi %d autres : vue", n);
    }
    // une roche qui traverse : là quand il arrive, ou plus là
    for (int i = 0; i < 2; i++) {
        scene(0);
        motif(v3(4000, 0, 0), 1, 1);
        Roche r = un_rocher(v3(960, i ? 300 : 560, 0), 40, v3(0, -500, 0));
        voler(i ? 850 : 200, &r, 1, NULL, v3(0, 0, 0));   // 0,8 s de vol devant : elle sera à 100 de côté, ou déjà passée
        VOIR((barree(1) == 0) == i, "une roche qui traverse (%d) : à %.0f", i, g_pose[g_nents - 1].p.y);
    }
    // la gâchette lâchée, ou la cible perdue, en plein détour : il le finit ; la voie libre, il ne fait plus rien
    for (int i = 0; i < 18; i++) {
        scene(1200);
        uint8_t *a = motif(v3(3500, 0, 0), 1, 1);
        Roche r = un_rocher(v3(5000, i & 1 ? 40 : -40, 0), 200, v3(0, 0, 0));
        int touches = voler(2900 + 100 * (i % 6 / 2), &r, 1, a, v3(3500, 0, 0));   // le détour commence vers 2800
        const int perdue = i / 6 == 1;
        if (perdue) deplacer(a, v3(-9000, 0, 0));   // plus de cible, la gâchette reste tenue
        else g_tenus = 0;
        if (i >= 12) passer(100, (Mains){0}), g_pause = 1, passer(5000, (Mains){0}), g_pause = 0;   // une pause ne compte pas
        touches += voler(1600, &r, 1, NULL, v3(0, 0, 0));
        VOIR(!touches, "lâchée ou perdue en plein détour (%d) : touchée", i);
        VOIR(!rec_vise(), "plus de cible (%d)", i);
        Vise q;
        LIRE(q, g_vise);
        VOIR(!q.voie.detour && fabsf(EC(g_entree_o + 0x120, float)) < 1, "la voie libre, il ne mène plus rien (%d) : %f", i, EC(g_entree_o + 0x120, float));
        un_rocher(plus(g_pose[g_ent_vaisseau].p, v3(1000, 0, 0)), 200, v3(0, 0, 0));
        voler(2000, NULL, 0, NULL, v3(0, 0, 0));
        LIRE(q, g_vise);
        g_tenus = B(SAR_PAD_ZL);
        VOIR(!q.voie.detour, "bien après, il ne s'en mêle plus (%d)", i);
    }
    // une tour qui bascule vers lui, ou debout ; des bras qui s'ouvrent ; un robot qui saute, encore au sol
    for (int i = 0; i < 4; i++) {
        scene(0);
        motif(v3(4000, 0, 0), 1, 1);
        const V3 p = i < 2 ? v3(900, 420, 0) : i == 2 ? v3(960, 560, 0) : v3(900, 0, -350);
        uint8_t *o = i == 3 ? ennemi(0x80df952c, "as_jump.vscript", p, 0) : motif(p, 97, 0);
        const int ent = entite_n(EC(fiche(o) + 8, uint64_t));
        uint8_t *b = boite(ent, 0, i < 2 ? v3(0, 0, 400) : v3(0, 0, 0), i < 2 ? v3(50, 50, 400) : v3(40, 40, 40));
        for (int t = 0; t < 14; t++) {
            const float a = (i ? 0 : 0.5f) * (float)t / 60;
            g_pose[ent].q = (Q4){sinf(a), 0, 0, cosf(a)};
            if (i == 2) EC(b + 0xa4, float) = -500 * (float)t / 60;
            passer(17, (Mains){.boutons = B(SAR_PAD_ZL)});
        }
        VOIR((barree(1) != 0) == (i != 1), "ce qui bascule, s'ouvre ou saute, cas %d", i);
    }
    // un plafond bas ; la cible se voit dessous
    scene(0);
    motif(v3(4000, 0, 0), 1, 1), mur(v3(600, -3000, 40), v3(1200, 3000, 3000));
    VOIR(barree(300), "un plafond bas : vu");
    // une plaque mince, à toutes les hauteurs qui toucheraient la coque, et entre les rayons
    for (int i = -10; i <= 10; i++)
        for (int k = 0; k < 2; k++) {
            const float e = 5.7f * (float)i;
            if (!i) continue;   // pile au milieu, elle cache la cible : pas de verrou
            scene(0);
            motif(v3(4000, 0, 0), 1, 1);
            if (k) mur(v3(700, e - 2, -400), v3(1100, e + 2, 400));
            else mur(v3(700, -400, e - 2), v3(1100, 400, e + 2));
            VOIR(barree(300), "une plaque mince à %.0f (%d) : vue", e, k);
        }
    // ce qui n'a pas de corps ne gêne pas ; la même boîte, sur une roche, si
    for (int i = 0; i < 6; i++) {
        scene(0);
        motif(v3(4000, 0, 0), 1, 1);
        const V3 p = v3(700, 0, 0);
        uint8_t *o = i == 1 ? ennemi(0xc5af6b08, "effet", p, 0) : i == 2 ? ennemi(0x12345678, "autre", p, 2) : motif(p, 97, 0);
        uint8_t *b = boite(entite_n(EC(fiche(o) + 8, uint64_t)), 0, v3(0, 0, 0), v3(60, 60, 60));
        if (i == 3) o[0x496] = 1;   // un ailier
        if (i == 4) o[0xf4] = 0;    // absent de l'image
        if (i == 5) b[0x64] = 0;    // une forme éteinte
        VOIR((barree(300) == 0) == (i > 0), "sur la voie, cas %d", i);
    }
    // les formes : une boîte tournée, agrandie, décalée ; une boule, une gélule
    remettre();
    SarCpu c = {{0}};
    motif(v3(1000, 200, 30), 97, 0);
    const int e = g_nents - 1;
    g_pose[e].q = (Q4){0, 0, sqrtf(0.5f), sqrtf(0.5f)}, g_pose[e].s = v3(2, 2, 2);
    Bloc x = {0};
    VOIR(bloc_de(&c, adr(g_vm), adr(boite(e, 0, v3(10, 0, 5), v3(60, 40, 20))), &x) && norme(moins(x.p, v3(1000, 220, 40))) < 0.1f && norme(moins(x.demi, v3(120, 80, 40))) < 0.1f, "une boîte tournée, agrandie, décalée");
    for (int i = 0; i < 2; i++) {
        uint8_t *o = composant(e, type_de(i ? 0x45ac1e41 : 0x38ee9800, "forme", 0, NULL));
        const uint64_t k = EC(o + 0x30, uint64_t);
        EC(k + 0x228, float) = i ? 100 : 70, EC(k + 0x238, uint8_t) = 4;
        if (i) EC(k + 0x240, float) = 30, EC(k + 0x250, uint8_t) = 4;
        VOIR(bloc_de(&c, adr(g_vm), adr(o), &x) && fabsf(x.demi.x - (i ? 160 : 140)) < 0.1f && fabsf(x.demi.z - (i ? 160 : 140)) < 0.1f, "une forme ronde (%d) : %.0f", i, x.demi.x);
    }
    // un maillage : sa taille vient de la physique
    static uint64_t physique[0x100], table[16], cles[8], entrees[4 * 16], objets[2 * 64], poignees[2 * 16];
    uint8_t *mailles = composant(e, type_de(0x91fbbf2a, "enemy_physics_arbitrary_mesh", 0, NULL));
    VOIR(bloc_de(&c, adr(g_vm), adr(mailles), &x) && x.demi.x == 80, "un maillage inconnu de la physique");
    EC(g_appli + 0x9f0, uint64_t) = adr(physique), EC(physique, float) = 0, EC((uint8_t *)physique + 0x190, float) = 0.01f, EC((uint8_t *)physique + 0x488, uint64_t) = adr(table);
    EC((uint8_t *)table + 0x18, int32_t) = 3, EC((uint8_t *)table + 0x38, uint64_t) = adr(cles), EC((uint8_t *)table + 0x48, uint64_t) = adr(entrees);
    for (int i = 0; i < 3; i++) EC((uint8_t *)cles + 16 * i + 8, int32_t) = 3 - i;
    for (int i = 0; i < 2; i++) {
        uint8_t *s = (uint8_t *)entrees + 0x80 * (2 * i + 1), *o = (uint8_t *)objets + 0x200 * i, *h = (uint8_t *)poignees + 0x80 * i;
        const V3 bas = v3(10 + 2 * (float)i, -4, -1), haut = v3(16 + 2 * (float)i, 4, 3);
        EC(s + 0x58, uint64_t) = fiche(mailles), EC(s + 0x18, uint64_t) = adr(o), EC(o + 0x120, uint64_t) = adr(s), EC(o + 0xc8, uint64_t) = adr(h), EC(h, uint64_t) = adr(o);
        memcpy(h + 0x20, &bas, 12), memcpy(h + 0x30, &haut, 12);
    }
    VOIR(bloc_de(&c, adr(g_vm), adr(mailles), &x) && norme(moins(x.p, v3(1400, 0, 100))) < 0.1f && norme(moins(x.demi, v3(400, 400, 200))) < 0.1f, "un maillage en deux morceaux : (%f %f %f), %f", x.p.x, x.p.y, x.p.z, x.demi.x);
    EC(g_appli + 0x9f0, uint64_t) = 0;
    // le chemin prévu, contre le vaisseau des essais, et dans un virage
    remettre();
    regler(R_VERROU, 0);
    for (int i = 0; i < 40; i++) {
        const V3 depart = g_pose[g_ent_vaisseau].p;
        const Axe a = {.o = depart, .d = ligne_du_vaisseau(), .glisse = 1, .couloir = 1, .rails = 1, .rail = {1, 0, 0}, .milieu = {depart.x, 0, 0}, .vire = 69};
        const V3 u = vers((float)(rand() % 70 - 35), (float)(rand() % 50 - 25));
        const Chemin m = chemin(&a, u, 2904, 2.42f);
        for (int t = 1; t <= 145; t++) {   // le stick que le suivi donnerait
            const float l = EC(g_vaisseau_o + 0x1b0, float), h = EC(g_vaisseau_o + 0x1ac, float);
            EC(g_entree_o + 0x120, float) = borne(-(l + 3.8f * (lacet_de(u) - l)) / 0.68f, -60, 60), EC(g_entree_o + 0x124, float) = borne(-(h + 3.8f * (tangage_de(u) - h)) / 0.68f, -60, 60);
            g_couloir = 1, original_vol(NULL), g_couloir = 0;
            const V3 p = g_pose[g_ent_vaisseau].p, q = point_de(&m, (float)t / 145.2f);
            VOIR(hypotf(p.y - q.y, p.z - q.z) < 100 && fabsf(p.x - q.x) < 90, "chemin prévu %d, étape %d : (%.0f %.0f %.0f) au lieu de (%.0f %.0f %.0f)", i, t, q.x, q.y, q.z, p.x, p.y, p.z);
        }
    }
    const Axe virage = {.o = {0, 300, 0}, .d = {1, 0, 0}, .glisse = 1, .couloir = 1, .rails = 1, .rail = {1, 0, 0}, .vire = 69, .tourne = 30};
    const Chemin m = chemin(&virage, v3(1, 0, 0), 2400, 2);   // 60 degrés sur un cercle de rayon 2292, 300 à gauche des rails
    VOIR(norme(moins(m.p[VIRAGE], v3(1200 / (30 / DEG) * sinf(60 / DEG) - 300 * sinf(60 / DEG), 1200 / (30 / DEG) * (1 - cosf(60 / DEG)) + 300 * cosf(60 / DEG), 0))) < 30, "un virage des rails : (%f %f)", m.p[VIRAGE].x, m.p[VIRAGE].y);
    remettre();
}
// La table de la physique : n entrées, les premières à ces maillages
static void table_physique(uint8_t *const *m, const V3 *centre, const V3 *demi, int nm, int n) {
    uint8_t *p = calloc(1, 0x800), *t = calloc(1, 0x80), *cles = calloc((size_t)n, 16), *entrees = calloc((size_t)n, 0x80);
    EC(p + 0x190, float) = 0.01f, EC(p + 0x488, uint64_t) = adr(t);
    EC(t + 0x18, int32_t) = n, EC(t + 0x38, uint64_t) = adr(cles), EC(t + 0x48, uint64_t) = adr(entrees);
    for (int i = 0; i < n; i++) {
        const int j = (int)((uint64_t)i * 7919 % (uint64_t)n);
        uint8_t *e = entrees + 0x80 * i;
        EC(cles + 16 * i + 8, int32_t) = j;
        EC(e + 0x58, uint64_t) = i < nm ? fiche(m[i]) : 0x100000000ull + 0x58ull * (uint64_t)i;
        if (i >= nm) continue;
        uint8_t *o = calloc(1, 0x200), *h = calloc(1, 0x80);
        const V3 bas = fois(moins(centre[i], demi[i]), 0.01f), haut = fois(plus(centre[i], demi[i]), 0.01f);
        EC(e + 0x18, uint64_t) = adr(o), EC(o + 0x120, uint64_t) = adr(e), EC(o + 0xc8, uint64_t) = adr(h), EC(h, uint64_t) = adr(o);
        memcpy(h + 0x20, &bas, 12), memcpy(h + 0x30, &haut, 12);
    }
    g_physique = adr(p);
}
static uint8_t *maillage(V3 p) {
    static uint8_t *t;
    if (!t) t = type_de(0x91fbbf2a, "enemy_physics_arbitrary_mesh", 0, NULL);
    motif(p, 97, 0);
    uint8_t *m = composant(g_nents - 1, t);
    m[0x64] = 1;
    return m;
}
// Une roche dont seule la physique connaît la taille, devant une cible ordinaire, puis devant un boss : lui ne demande aucun rayon,
// et la physique doit être finie quand même avant de lire sa table
static void essai_table(void) {
    for (int i = 0; i < 2; i++) {
        scene(0);
        if (i) ennemi(0x1c91c4bb, "boss", v3(4000, 0, 0), 1);
        else motif(v3(4000, 0, 0), 1, 1);
        uint8_t *m[3] = {maillage(v3(900, 420, 0)), maillage(v3(900, 2400, 0)), maillage(v3(900, -2400, 0))};
        const V3 c[3] = {v3(900, 200, 0), v3(900, 2400, 0), v3(900, -2400, 0)}, d[3] = {v3(200, 260, 200), v3(90, 90, 90), v3(90, 90, 90)};
        table_physique(m, c, d, 3, 50);
        const int b = barree(300);
        VOIR(rec_vise() && b, "un maillage devant %s : barré %d", i ? "un boss" : "une cible", b);
        g_physique = 0;
    }
}
// Construit sans le suivi : verrou, tirs et ralenti, mais jamais la main sur le stick
static void essai_sans_suivre(void) {
    g_suivre = SANS;
    const int genres[] = {F_VOL_ARWING, F_VOL_SOUSMARIN, F_VOL_LANDMASTER};
    for (int i = 0; i < 18; i++) {
        scene(1200);
        regler(R_VERROU, 1 + i % 3), regler(R_RALENTI, 1), g_genre = genres[i / 3 % 3];
        uint8_t *a = motif(v3(6000, 400, 60), 1, 1);
        if (i >= 9) un_rocher(v3(2500, 0, 0), 60, v3(0, 0, 0));
        int pris = 0;
        for (int t = 0; t < 60; t++) {
            const int lx = t < 20 ? 0 : 300 * (t - 40);
            if (t == 45) deplacer(a, v3(-9000, 0, 0));   // perdue
            passer(40, (Mains){.boutons = i % 3 == 1 && t != 2 ? 0 : t < 52 ? B(SAR_PAD_ZL) : 0, .lx = lx});
            pris += rec_vise() == fiche(a);
            for (int k = 0; k < 2; k++) {
                const float x = EC(g_entree_o + 0x118 + 4 * k, float) * 60;
                VOIR(fabsf(EC(g_entree_o + 0x120 + 4 * k, float) - x) < 0.01f, "sans suivi (%d), le stick est au joueur : %f au lieu de %f", i, EC(g_entree_o + 0x120 + 4 * k, float), x);
            }
        }
        VOIR(pris > 20, "sans suivi (%d), le verrou tient : %d", i, pris);
    }
    g_suivre = SEUL, g_genre = F_VOL_ARWING;
}
// Construit pour aider : le stick change seulement quand le joueur pousse vers la cible verrouillée, et que la voie est libre
static float ajoute(void) {   // ce que le vaisseau va lire, moins ce que le joueur pousse
    const float *a = &EC(g_entree_o + 0x118, float), *b = &EC(g_entree_o + 0x120, float);
    return sqrtf((b[0] / 60 - a[0]) * (b[0] / 60 - a[0]) + (b[1] / 60 - a[1]) * (b[1] / 60 - a[1]));
}
static void essai_aide(void) {
    g_suivre = AIDE;
    const int genres[] = {F_VOL_ARWING, F_VOL_SOUSMARIN, F_VOL_LANDMASTER};
    enum { VERS, REPOS, AILLEURS, ROCHE, INTERIEUR, ZERO, OUVERT, CAS };
    static const char *const noms[] = {"vers elle", "au repos", "ailleurs", "une roche devant elle", "vue intérieure", "force 0", "sans verrou"};
    for (int i = 0; i < 3 * CAS * 2; i++) {
        const int cas = i / 3 % CAS, cote = i < 3 * CAS ? 1 : -1, tourelle = genres[i % 3] == F_VOL_LANDMASTER;
        scene(genres[i % 3] == F_VOL_ARWING ? 1200 : 400);
        g_genre = genres[i % 3];
        if (cas == ZERO) regler(R_SUIVI, 0);
        if (cas == INTERIEUR) EC(g_etat_o + 0x7c, int32_t) = 1;
        uint8_t *a = motif(v3(5000, 900.0f * (float)cote, 60), 1, 1);   // à gauche si cote vaut 1
        const uint64_t b = cas == OUVERT ? 0 : B(SAR_PAD_ZL);
        passer(300, (Mains){.boutons = b});
        VOIR(cas == OUVERT || rec_vise() == fiche(a), "aide (%s) : pas de cible", noms[cas]);
        if (cas == ROCHE) {   // posée devant lui, sur la ligne
            const V3 s = g_pose[g_ent_vaisseau].p;
            const Pose *p = &g_pose[entite_n(EC(fiche(a) + 8, uint64_t))];
            if (tourelle) un_rocher(plus(s, fois(moins(p->p, s), 0.09f)), 60, v3(0, 0, 0));   // lui va lentement et regarde moins loin
            else un_rocher(plus(s, fois(moins(p->p, s), 0.22f)), 90, v3(0, 0, 0));
            passer(200, (Mains){.boutons = b});
        }
        float plus_ = 0, tourne = 0;
        for (int t = 0; t < 14; t++) {
            passer(34, (Mains){.boutons = b, .lx = cas == REPOS ? 0 : cas == AILLEURS ? 16000 * cote : -16000 * cote});
            plus_ = fmaxf(plus_, ajoute());
            if (tourelle && g_tourelle.ns) tourne = fmaxf(tourne, fabsf(g_tourelle.x - EC(g_entree_o + 0x118, float)));
        }
        if (tourelle) VOIR(cas == VERS || cas == ROCHE ? tourne > 0.1f : tourne < 0.001f, "aide, %s : la tourelle change de %f", noms[cas], tourne);
        if (cas == VERS) VOIR(plus_ > 0.1f, "aide, véhicule %d, %s : le stick ne change pas (%f)", i % 3, noms[cas], plus_);
        else VOIR(plus_ < 0.001f, "aide, véhicule %d, %s : le stick change de %f", i % 3, noms[cas], plus_);
        if (cas == INTERIEUR) EC(g_etat_o + 0x7c, int32_t) = 0;
    }
    // Le bouton relâché, ou la vue qui change : le stick redevient le sien, tout de suite ou presque
    for (int i = 0; i < 2; i++) {
        scene(1200), g_genre = F_VOL_ARWING;
        motif(v3(5000, 900, 60), 1, 1);
        passer(300, (Mains){.boutons = B(SAR_PAD_ZL)}), passer(120, (Mains){.boutons = B(SAR_PAD_ZL), .lx = -16000});
        VOIR(ajoute() > 0.05f, "aide : %f avant de relâcher", ajoute());
        if (i) EC(g_etat_o + 0x7c, int32_t) = 1;
        passer(i ? 40 : 150, (Mains){.boutons = i ? B(SAR_PAD_ZL) : 0, .lx = -16000});
        VOIR(ajoute() < 0.001f, "aide, %s : encore %f", i ? "vue intérieure" : "relâché", ajoute());
        EC(g_etat_o + 0x7c, int32_t) = 0;
    }
    // Le Landmaster roule : le sol, juste sous lui, n'est pas un mur. Un vrai mur en est un, et sa caisse lui est rendue sans à-coup.
    for (int i = 0; i < 5; i++) {   // 4 : sous un pont
        scene(400), g_genre = F_VOL_LANDMASTER;
        const V3 s = g_pose[g_ent_vaisseau].p;
        motif(v3(5000, 900, 160), 1, 1);
        if (i < 3) mur(v3(-9000, -9000, s.z - 500), v3(90000, 9000, s.z - (const float[]){5, 20, 60}[i]));
        if (i == 4) mur(v3(s.x + 600, -9000, s.z + 130), v3(s.x + 900, 9000, s.z + 160));
        float saut = 0, change = 0, avant = 0;
        int barre = 0, libre = 0;
        for (int t = 0; t < 120; t++) {
            if (i == 3 && t == 60) mur(v3(s.x + 700, -900, -900), v3(s.x + 760, 900, 900));   // à 300 devant lui
            if (i == 3 && t == 90) g_nmurs = 0;
            const int n = g_etapes;
            while (g_etapes == n) passer(1, (Mains){.boutons = B(SAR_PAD_ZL), .lx = -16000});
            const float a = 60 * (EC(g_entree_o + 0x120, float) / 60 - EC(g_entree_o + 0x118, float));
            if (t > 30) saut = fmaxf(saut, fabsf(a - avant)), change = fmaxf(change, fabsf(a));
            avant = a;
            Vise v;
            LIRE(v, g_vise);
            if (t > 30) barre += v.voie.barre > 0, libre += !v.voie.barre;
        }
        VOIR(rec_vise() && change > 6, "Landmaster, sol %d : la caisse n'est pas aidée (%f)", i, change);
        if (i != 3) VOIR(!barre, "Landmaster, sol %d : pris pour un mur, %d fois", i, barre);
        else VOIR(barre && libre && saut < 9.1f, "Landmaster, un mur devant lui (%d étapes sur %d) : un à-coup de %f", barre, barre + libre, saut);
    }
    // Le joueur des essais dans le jeu (RECOMP_EXTRAS_PLAYER=1), sans et avec l'aide : il vise mieux avec
    double loin[2] = {0};
    for (int i = 0; i < 2; i++) {
        scene(1200), g_joueur = 1, regler(R_SUIVI, i ? 60 : 0);
        uint8_t *a = motif(v3(4000, 700, 60), 1, 1);
        for (int k = 0; k < 400; k++) {
            deplacer(a, v3(g_pose[g_ent_vaisseau].p.x + 4000, 900 * sinf((float)k / 50), 60 + 200 * cosf((float)k / 70)));
            passer(17, (Mains){.boutons = B(SAR_PAD_ZL)});
            if (k > 60) loin[i] += verrou().angle / 340;
        }
    }
    printf("le joueur des essais : à %.1f degrés seul, %.1f aidé\n", loin[0], loin[1]);
    VOIR(loin[0] < 20 && loin[1] < 0.6 * loin[0], "le joueur des essais : à %.1f degrés seul, %.1f aidé", loin[0], loin[1]);
    g_joueur = 0, regler(R_SUIVI, 60);
    g_suivre = SEUL, g_genre = F_VOL_ARWING;
}
// Un choc, le journal ouvert : ce qui est autour est dit, sans tirer de rayon avant que la physique ait fini
static void essai_choc(void) {
    scene(1200);
    motif(v3(6000, 400, 60), 1, 1), un_rocher(v3(1600, 200, 0), 60, v3(0, 0, 0));
    EC(g_etat_o + 0xac, float) = 100;
    voler(500, NULL, 0, NULL, v3(0, 0, 0));
    const int avant = g_rayons;
    EC(g_etat_o + 0xac, float) = 60;
    voler(100, NULL, 0, NULL, v3(0, 0, 0));
    VOIR(!g_trace || g_rayons > avant, "un choc : le journal regarde autour");
}
static void essai_automatique(void) {
    remettre();
    regler(R_VERROU, 3);
    g_vitesse = 0;
    uint8_t *a = motif(v3(3500, 300, 0), 1, 1);
    motif(v3(3500, -900, 0), 1, 1);
    g_dernier_son = 0;
    passer(500, kRien);
    VOIR(rec_vise() == fiche(a), "prise d'elle-même");
    VOIR(fabsf(EC(g_vaisseau_o + 0x1b0, float)) < 0.01f, "sans faire tourner le vaisseau : %f", EC(g_vaisseau_o + 0x1b0, float));
    VOIR(g_dernier_son == 0, "sans bruit");
    VOIR(tirer(F_LASER, v3(1, 0, 0)) < 0.2f, "les tirs y vont");
    peindre("4-automatique");
    passer(100, (Mains){.rx = 30000});
    VOIR(g_tous & B(SAR_PAD_UP), "le stick droit garde ses gestes");
    passer(100, kRien);
    passer(700, (Mains){.boutons = B(SAR_PAD_ZL)});
    VOIR(rec_vise() == fiche(a) && ecart_angle(moins(verrou().p, g_pose[g_ent_vaisseau].p), ligne_du_vaisseau()) < 1.5f, "le bouton tenu : il suit");
    VOIR(g_dernier_son == g_son_visee[SON_VERROU], "et le dit");
}

static void essai_tirs(void) {
    remettre();
    regler(R_VERROU, 1), regler(R_SUIVI, 0);
    g_vitesse = 0;
    motif(v3(3500, 400, 100), 1, 1);
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    passer(200, tenu);
    VOIR(verrou().actif && fabsf(EC(g_vaisseau_o + 0x1b0, float)) < 0.01f, "suivi à 0 : le vaisseau reste droit");
    VOIR(tirer(F_LASER, v3(1, 0, 0)) < 0.05f, "le laser va sur la cible");
    VOIR(tirer(F_LASER_LANDMASTER, v3(1, 0, 0)) < 0.05f, "celui du Landmaster aussi");
    VOIR(tirer(F_LASER, unitaire(v3(1, -0.3f, 0))) > 20, "de trop loin de côté, il part droit");
    regler(R_FLECHIR, 0);
    VOIR(tirer(F_LASER, v3(1, 0, 0)) > 5, "réglage à 0 : il part droit");
    regler(R_FLECHIR, 10);
    g_etranger = 1;
    const V3 ici = g_pose[g_ent_vaisseau].p;
    g_pose[g_ent_vaisseau].p = v3(0, 900, 0);   // un équipier tire (l'arme est la même dans ce faux jeu, son possesseur non)
    VOIR(tirer(F_LASER, v3(1, 0, 0)) > 5, "le tir d'un équipier est laissé");
    g_pose[g_ent_vaisseau].p = ici, g_etranger = 0;
    // la bombe et le tir chargé reçoivent la cible
    tirer(F_BOMBE, v3(1, 0, 0));
    VOIR(!memcmp(g_tir[0].o, valeur_cible(&(Verrou){.cle = verrou().cle}).o, 24), "la bombe la suit");
    tirer(F_TIR_CHARGE, v3(1, 0, 0));
    VOIR(EC(g_tir[0].o, uint64_t) == rec_vise() && g_tir[0].o[16] == 0x12, "le tir chargé la suit");
    // le verrouillage du jeu, seulement pendant la charge
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0, "pas de charge : rien");
    EC(g_etat_o + 0xc4, float) = 0.6f;
    passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == rec_vise() && g_combat_o[0xf0] == 0x12, "charge : le jeu verrouille la même");
    EC(g_etat_o + 0xc4, float) = 0.3f;
    passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == rec_vise(), "elle retombe : encore");
    EC(g_etat_o + 0xc4, float) = 0;
    passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0 && EC(g_combat_o + 0xe8, int32_t) == -1, "partie : rendu");
    EC(g_etat_o + 0xc4, float) = 1;
    passer(100, tenu);
    passer(100, kRien);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0, "bouton lâché en pleine charge : rendu");
    EC(g_etat_o + 0xc4, float) = 0;
    // hors de portée des lasers : verrouillée, montrée, mais les tirs restent droits
    remettre();
    regler(R_VERROU, 1), regler(R_SUIVI, 0);
    g_vitesse = 0;
    motif(v3(7500, 700, 0), 1, 1);
    passer(200, tenu);
    VOIR(verrou().actif && tirer(F_LASER, v3(1, 0, 0)) > 4, "trop loin : verrouillée, tir droit");
    peindre("5-trop-loin");
    // et si le tir passe à la position future d'une cible rapide
    remettre();
    regler(R_VERROU, 1), regler(R_SUIVI, 0);
    g_vitesse = 0;
    uint8_t *a = motif(v3(4000, -750, 0), 1, 1);
    const int n = entite_n(EC(fiche(a) + 8, uint64_t));
    for (int i = 0; i < 40; i++) g_pose[n].p.y += 1200 / 60.0f, passer(17, tenu);
    tirer(F_LASER, v3(1, 0, 0));
    Q4 q;
    memcpy(&q, g_tir[2].o, 16);
    const V3 d = q_avant(q), depart = v3(66, 0, 0);
    const float t = (4000 - 66 - 533) / 14760.0f, y = d.y / d.x * (4000 - 66), futur = g_pose[n].p.y + 1200 * t;
    (void)depart;
    VOIR(fabsf(y - futur) < 45, "cible en travers : le tir passe à %f de l'endroit où elle sera", y - futur);
}

static uint8_t *granga(V3 p, int n[6]) {
    uint8_t *o = ennemi(0x9d90bf26, "cn_boss", p, 1), *b[6];
    const int racine = entite_n(EC(fiche(o) + 8, uint64_t));
    static const V3 ou[6] = {{150, 0, 900}, {0, 420, 700}, {0, -420, 700}, {-80, 0, 1100}, {0, 200, 200}, {0, -200, 200}};
    int vies[30] = {0};
    for (int i = 0; i < 6; i++) {
        const int e = n[i] = nouvelle_entite(plus(p, ou[i]));
        enfant(racine, e);
        g_pose[e].q = (Q4){0, 0, 0.70710678f, 0.70710678f}, g_pose[e].s = v3(2, 2, 2);   // tournée d'un quart : l'écart de la boîte aussi
        b[i] = boite(e, i, v3(10, 0, 5), v3(60, 40, 40));
    }
    static const uint8_t idx[] = {29, 26, 27, 28, 24, 25};
    for (int i = 0; i < 6; i++) vies[idx[i]] = 40;
    liste_de(o, 0x3a0, 0, 6, 0x12, b), liste_de(o, 0x4b8, 1, 30, 1, vies);
    return o;
}
static void essai_boss(void) {
    remettre();
    regler(R_VERROU, 1), regler(R_SUIVI, 0);
    g_vitesse = 0;
    int e[6];
    uint8_t *o = granga(v3(4000, 0, -700), e);
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    passer(200, tenu);
    Verrou v = verrou();
    VOIR(v.actif && v.cle.rec == fiche(o) && v.cle.partie >= 0 && v.vie == 40, "une partie du boss : %d, vie %d", v.cle.partie, v.vie);
    const V3 c = plus(g_pose[e[v.cle.partie]].p, v3(0, 20, 10));
    VOIR(norme(moins(v.p, c)) < 0.1f, "au centre de sa boîte, tournée et agrandie : (%f %f %f)", v.p.x - c.x, v.p.y - c.y, v.p.z - c.z);
    peindre("6-boss");
    // toutes les parties passent, d'un coup de stick à l'autre
    int vues = 1 << v.cle.partie;
    for (int i = 0; i < 12; i++) {
        passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = 30000}), passer(60, tenu);
        vues |= 1 << verrou().cle.partie;
    }
    VOIR(vues == 63, "les six parties sont accessibles : %x", vues);
    // celle que l'on vise est détruite
    v = verrou();
    static const uint8_t idx[] = {29, 26, 27, 28, 24, 25};
    *element_de(o, 1, idx[v.cle.partie]) = 10;
    passer(100, tenu);
    VOIR(verrou().vie == 10 && verrou().vie_max == 40, "sa vie baisse : %d sur %d", verrou().vie, verrou().vie_max);
    *element_de(o, 1, idx[v.cle.partie]) = 0;
    passer(400, tenu);
    VOIR(verrou().actif && verrou().cle.partie != v.cle.partie, "détruite : une autre partie");
    // un tir chargé vers une partie va droit sur elle, sans la cible du jeu (il irait au milieu)
    VOIR(tirer(F_TIR_CHARGE, unitaire(v3(1, 0, 0))) < 0.3f && EC(g_tir[0].o, uint64_t) == 0, "tir chargé vers une partie");
    EC(g_etat_o + 0xc4, float) = 1;
    passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0, "pas de verrouillage du jeu sur une partie");
    EC(g_etat_o + 0xc4, float) = 0;
    // sans le détail des parties
    regler(R_PARTIES, 0);
    EC(o + 0xa0, float) = 500;
    passer(50, kRien), passer(200, tenu);
    v = verrou();
    float pres = 1e9f;
    for (int i = 0; i < 6; i++) pres = fminf(pres, norme(moins(v.p, plus(g_pose[e[i]].p, v3(0, 20, 10)))));
    VOIR(v.actif && v.cle.partie == TOUT_LE_BOSS && pres < 0.1f, "le boss entier, par un endroit qui prend des dégâts : partie %d, à %f d'une boîte", v.cle.partie, pres);
    const V3 une = v.p;
    passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = 30000}), passer(60, tenu);
    VOIR(norme(moins(verrou().p, une)) < 0.1f, "le détail ôté, le stick n'y passe plus d'une partie à l'autre");
    VOIR(tirer(F_TIR_CHARGE, unitaire(v3(1, 0, 0))) < 0.3f && EC(g_tir[0].o, uint64_t) == 0, "le boss entier : un tir chargé va aussi où est la marque");
    // l'endroit visé est détruit : le suivant, sans que le mod croie que le boss a bondi
    int la = 0;
    for (int i = 0; i < 6; i++) if (norme(moins(une, plus(g_pose[e[i]].p, v3(0, 20, 10)))) < 0.1f) la = i;
    const int sa_vie = *element_de(o, 1, idx[la]);
    for (int i = 0; i < 6; i++) if (i != la) g_pose[e[i]].p = plus(g_pose[e[la]].p, v3(0, 60 + 20 * (float)i, 0));   // tout près
    *element_de(o, 1, idx[la]) = 0;
    for (int i = 0; i < 12; i++) {
        passer(17, tenu);
        VOIR(verrou().actif && norme(verrou().v) < 1, "une autre partie n'est pas un déplacement : %f", norme(verrou().v));
    }
    VOIR(norme(moins(verrou().p, une)) > 50, "et la marque y est");
    *element_de(o, 1, idx[la]) = sa_vie;
    regler(R_PARTIES, 1);
    EC(o + 0x5c, int32_t) = 7;   // il meurt
    passer(700, tenu);
    VOIR(!verrou().actif, "il meurt : plus de cible");

    // un boss fermé : gris ; puis il s'ouvre
    remettre();
    regler(R_VERROU, 1);
    g_vitesse = 0;
    uint8_t *k = ennemi(0xfe17d836, "kt_boss", v3(4500, 0, 300), 1), *b[8] = {0};
    int vies[4] = {100, 100, 100, 100};
    const float angles[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; i++) b[i] = boite(nouvelle_entite(v3(4500, (float)(i - 1) * 500 - 250, 0)), i, v3(0, 0, 0), v3(100, 100, 30));
    liste_de(k, 0x3a0, 0, 8, 0x12, b), liste_de(k, 0x510, 1, 4, 1, vies), liste_de(k, 0x528, 2, 4, 4, angles);
    EC(k + 0x5c, int32_t) = 6;
    passer(300, tenu);
    VOIR(verrou().actif && verrou().ferme, "tout est fermé : pris quand même, en gris");
    peindre("7-ferme");
    const float ouvert = 40;
    memcpy(element_de(k, 2, 3), &ouvert, 4);
    passer(100, tenu);
    VOIR(verrou().actif && verrou().cle.partie == 3 && !verrou().ferme, "la trappe 3 s'ouvre : partie %d", verrou().cle.partie);

    // un ennemi ordinaire à boîtes sous lui (wagon), et la grue à point fixe
    remettre();
    regler(R_VERROU, 1);
    g_vitesse = 0;
    uint8_t *w = ennemi(0x43667aed, "mc_boss_bt", v3(3500, 300, 0), 0);
    const uint32_t base[] = {0x35e96fe3, 0x8ed78914, 0x8bea816f};
    EC(w, uint64_t) = adr(type_de(0x43667aed, "mc_boss_bt", 3, base));
    const int r = entite_n(EC(fiche(w) + 8, uint64_t)), milieu = nouvelle_entite(v3(3500, 300, 0)), fond = nouvelle_entite(v3(3600, 340, 120));
    enfant(r, milieu), enfant(milieu, fond), enfant(r, nouvelle_entite(v3(0, 0, 0)));
    boite(fond, 2, v3(0, 0, 0), v3(50, 50, 50));
    int vw[2] = {0, 30};
    liste_de(w, 0x5e8, 3, 2, 1, vw);
    passer(200, tenu);
    VOIR(verrou().actif && verrou().cle.partie == 2 && norme(moins(verrou().p, v3(3600, 340, 120))) < 0.1f, "la deuxième partie du wagon, trois étages plus bas : %d", verrou().cle.partie);
}

static void essai_ralenti(void) {
    remettre();
    regler(R_RALENTI, 1);
    const Mains clic = {.boutons = B(SAR_PAD_STICK_R)};
    passer(60, clic);
    VOIR(!(g_tous & B(SAR_PAD_STICK_R)), "le jeu ne voit pas le clic");
    passer(500, kRien);
    const float *f = &EC(g_appli + 0x148c, float);
    VOIR(fabsf(*f - 0.45f) < 0.001f, "ralenti à %f", *f);
    g_etapes = 0;
    passer(1000, kRien);
    VOIR(abs(g_etapes - 27) <= 1, "%d étapes par seconde", g_etapes);
    peindre("8-ralenti");
    // le tir rapide garde sa cadence dans le temps du jeu
    regler(R_DUREE, 6);
    g_appuis_a = 0;
    passer(2000, (Mains){.boutons = B(SAR_PAD_ZR)});
    VOIR(abs(g_appuis_a - 4) <= 1, "tir rapide au ralenti : %d appuis en 2 s (au lieu de 8 ou 9)", g_appuis_a);
    passer(60, clic), passer(500, kRien);
    VOIR(*f == 1, "un second clic le finit : %f", *f);
    g_appuis_a = 0;
    passer(2000, (Mains){.boutons = B(SAR_PAD_ZR)});
    VOIR(abs(g_appuis_a - 9) <= 1, "tir rapide : %d appuis en 2 s", g_appuis_a);
    // pause, chargement (plus aucun script), mode éteint : 1 dans tous les cas
    passer(60, clic), passer(300, kRien);
    VOIR(*f < 0.6f, "ralenti de nouveau");
    g_pause = 1, passer(120, kRien);
    VOIR(*f == 1, "pause : %f", *f);
    g_pause = 0, passer(300, kRien);
    VOIR(*f == 1, "il ne reprend pas tout seul");
    passer(60, clic), passer(300, kRien);
    for (int i = 0; i < 60; i++) g_ns += 5000000, image();   // un à-coup de 300 ms
    VOIR(*f < 0.6f, "un à-coup du jeu ne l'arrête pas : %f", *f);
    for (int i = 0; i < 100; i++) g_ns += 5000000, image();   // un chargement : les images sont présentées, aucun script ne passe
    VOIR(*f == 1, "chargement : %f", *f);
    passer(300, kRien), passer(60, clic), passer(300, kRien);
    VOIR(*f < 0.6f, "et encore");
    regler(R_RALENTI, 0), passer(300, kRien);
    VOIR(*f == 1, "option ôtée en plein ralenti : %f", *f);
    // au bouton tenu, avec une réserve de 2 s
    regler(R_RALENTI, 2), regler(R_DUREE, 0), passer(100, kRien);
    passer(1000, clic);
    VOIR(*f < 0.5f, "tenu : %f", *f);
    for (int i = 0; i < 20; i++) {   // appuyé pendant une pause, encore tenu quand le vol reprend
        g_pause = 1, passer(400 + i, kRien), passer(50, clic);
        g_pause = 0, passer(200, clic);
        VOIR(*f < 0.9f, "appuyé hors du vol (%d) : %f", i, *f);
        passer(3000, kRien);
    }
    passer(200, clic);
    passer(400, kRien);
    VOIR(*f == 1, "lâché : %f", *f);
    passer(2500, clic);
    VOIR(*f == 1, "réserve vide : %f", *f);
    passer(100, kRien), passer(60, clic);
    peindre("9-vide");
    passer(1000, kRien);
    // des ennemis abattus la remplissent
    Montre m;
    LIRE(m, g_montre);
    const float avant = m.reserve;
    for (int i = 0; i < 5; i++) signaler(M_ABATTU);
    passer(600, kRien);
    LIRE(m, g_montre);
    VOIR(m.reserve > avant + 0.45f, "cinq ennemis abattus : %f -> %f", avant, m.reserve);
    // le clic du stick, un peu penché : aucune figure
    regler(R_RALENTI, 1);
    passer(24, (Mains){.rx = -22000});
    passer(80, (Mains){.boutons = B(SAR_PAD_STICK_R), .rx = -25000});
    passer(80, (Mains){.rx = -25000});
    VOIR(!(g_tous & B(SAR_PAD_DOWN)), "le clic a fait partir un demi-tour");
    passer(50, kRien), passer(150, (Mains){.rx = -25000});
    VOIR(g_tous & B(SAR_PAD_DOWN), "un vrai coup à gauche : demi-tour");
    passer(1500, kRien);
    // les effets, si le jeu a été reconstruit avec leur accroche
    EC(g_appli + 0x148c, float) = 0.5f;
    SarCpu c = {{0}};
    c.x[0] = 1;
    g_vregs[0][0] = 1 / 30.0f, g_origine = NULL;
    sur_effets(&c);
    VOIR(fabsf(g_vregs[0][0] - 1 / 60.0f) < 1e-5f && c.x[0] == 1, "effets : %f s par étape", g_vregs[0][0]);
    EC(g_appli + 0x148c, float) = 1;
}

// Le ralenti et la cible ensemble : la marque suit la cible sans trembler
static void essai_marque(void) {
    remettre();
    regler(R_VERROU, 1), regler(R_RALENTI, 1), regler(R_DUREE, 6), regler(R_SUIVI, 0);
    g_vitesse = 0;
    uint8_t *a = motif(v3(4000, -1200, 0), 1, 1);
    const int n = entite_n(EC(fiche(a) + 8, uint64_t));
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)};
    passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)});
    passer(600, tenu);
    float avant = -1, recul = 0, saut = 0;
    for (int i = 0; i < 240; i++) {
        const int e = g_etapes;
        passer(6, tenu);
        g_pose[n].p.y += 12.0f * (float)(g_etapes - e);
        Vise s;
        LIRE(s, g_vise);
        const float x = suite_lire(&s.cible, g_ns).x;
        if (i > 10) recul = fmaxf(recul, x - avant), saut = fmaxf(saut, avant - x);
        avant = x;
    }
    VOIR(rec_vise() == fiche(a) && recul < 0.0002f && saut < 0.0012f, "la marque : recul %f, saut %f", recul, saut);
    VOIR(g_montre_ms > 0, "montrée");
}

// Ce que les relectures ont trouvé, une fois corrigé
static void essai_relectures(void) {
    const Mains tenu = {.boutons = B(SAR_PAD_ZL)}, droite = {.rx = 30000};
    const uint64_t figures = B(SAR_PAD_UP) | B(SAR_PAD_DOWN);
    remettre();
    regler(R_VERROU, 1), regler(R_RALENTI, 1), regler(R_DUREE, 6);
    g_vitesse = 0;
    uint8_t *a = motif(v3(3500, 0, 0), 1, 1), *b = motif(v3(3500, -500, 0), 1, 1);
    // un à-coup, une pause : la même cible, sans la reprendre
    passer(300, tenu);
    VOIR(rec_vise() == fiche(a), "prise");
    for (int i = 0; i < 40; i++) g_ns += 5000000, image();
    passer(100, tenu);
    VOIR(rec_vise() == fiche(a), "un à-coup de 200 ms : la même");
    g_sons_joues = 0;
    g_pause = 1, passer(3000, tenu), g_pause = 0, passer(200, tenu);
    VOIR(rec_vise() == fiche(a) && !g_sons_joues, "une pause de 3 s : la même, sans bruit (%d)", g_sons_joues);
    // le stick droit clique et penche ensemble : il change de cible, et le clic ralentit
    passer(160, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)});
    VOIR(EC(g_appli + 0x148c, float) < 0.95f, "le clic ralentit");
    passer(300, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R), .rx = 30000});
    VOIR(rec_vise() == fiche(b) && !(g_tous & figures), "clic tenu, coup à droite : l'autre cible");
    passer(300, tenu), passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(400, tenu);
    // un coup juste après l'avoir abattue
    EC(fiche(b) + 0x44, int32_t) = 0;
    passer(20, tenu);
    passer(40, (Mains){.boutons = B(SAR_PAD_ZL), .rx = -30000});
    passer(150, tenu);
    VOIR(rec_vise() == fiche(a) && !(g_tous & figures), "un coup juste après l'avoir abattue");
    // le bouton tenu, plus rien à verrouiller : gauche et droite ne font toujours ni demi-tour ni looping
    EC(fiche(a) + 0x44, int32_t) = 0;
    passer(900, tenu);
    VOIR(!rec_vise(), "plus rien");
    passer(150, (Mains){.boutons = B(SAR_PAD_ZL), .rx = -30000});
    VOIR(!(g_tous & figures), "bouton tenu, sans cible, à gauche : %llx", (unsigned long long)g_tous);
    passer(100, tenu), passer(150, (Mains){.boutons = B(SAR_PAD_ZL), .rx = 30000});
    VOIR(!(g_tous & figures), "bouton tenu, sans cible, à droite : %llx", (unsigned long long)g_tous);
    passer(100, kRien), passer(150, droite);
    VOIR(g_tous & B(SAR_PAD_UP), "relâché : looping");
    passer(100, kRien);
    // le stick penché depuis le menu : rien tant qu'il n'est pas revenu au milieu
    g_pause = 1, passer(100, kRien), passer(200, droite), g_pause = 0, passer(300, droite);
    VOIR(!(g_tous & figures), "penché pendant la pause : rien en revenant");
    passer(60, kRien), passer(150, droite);
    VOIR(g_tous & B(SAR_PAD_UP), "revenu au milieu : looping");
    passer(100, kRien);

    // un appui sur deux : un nouveau niveau commence sans verrouillage
    remettre();
    regler(R_VERROU, 2);
    g_vitesse = 0;
    motif(v3(3500, 100, 0), 1, 1);
    passer(50, tenu), passer(400, kRien);
    VOIR(rec_vise(), "mis d'un appui");
    nouveau_monde();
    motif(v3(3500, 100, 0), 1, 1);
    passer(600, kRien);
    VOIR(!rec_vise(), "un nouveau vaisseau : ôté");
    passer(50, tenu), passer(400, kRien);
    VOIR(rec_vise(), "un seul appui le remet");

    // le tir rapide prend le bouton du verrouillage : sans bouton, il ne reste pas mis
    regler(R_TIR, 2);
    passer(300, kRien);
    VOIR(!rec_vise(), "plus de bouton : ôté");

    // le stick jeté d'un bord à l'autre entre deux lectures : deux coups
    remettre();
    regler(R_VERROU, 1);
    g_vitesse = 0;
    motif(v3(3500, 0, 0), 1, 1), motif(v3(3500, -500, 0), 1, 1), motif(v3(3500, 500, 0), 1, 1);
    passer(300, tenu);
    const uint64_t premiere = rec_vise();
    passer(60, (Mains){.boutons = B(SAR_PAD_ZL), .rx = 30000});
    const uint64_t deuxieme = rec_vise();
    passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = -30000});
    VOIR(premiere && deuxieme != premiere && rec_vise() == premiere, "à droite puis droit à gauche : retour à la première");
    passer(50, kRien);

    // quelqu'un d'une autre machine : ni visée ni ralenti, et les boutons rendus
    remettre();
    regler(R_VERROU, 1), regler(R_RALENTI, 1);
    g_vitesse = 0;
    motif(v3(3500, 0, 0), 1, 1);
    passer(200, tenu), passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(400, tenu);
    VOIR(rec_vise() && EC(g_appli + 0x148c, float) < 0.6f, "seul : visée et ralenti");
    g_autrui = 1, appeler(F_RETICULE, g_reticule_o, 0, NULL), g_autrui = 0;
    passer(400, tenu);
    VOIR(!rec_vise() && EC(g_appli + 0x148c, float) == 1, "à plusieurs : ni l'une ni l'autre (%f)", EC(g_appli + 0x148c, float));
    passer(50, kRien), passer(100, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)});
    VOIR((g_tous & (B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R))) == (B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)), "les boutons sont rendus : %llx", (unsigned long long)g_tous);
    passer(10500, kRien), passer(200, tenu);
    VOIR(rec_vise(), "seul depuis 10 s : elle remarche");

    // l'arme nomme l'entité qui la porte : la sienne, ou celle d'un équipier juste à côté
    remettre();
    regler(R_VERROU, 1), regler(R_SUIVI, 0);
    g_vitesse = 0;
    motif(v3(3500, 300, 0), 1, 1);
    passer(200, tenu);
    g_etranger = 1;
    refer_entite(g_arme_o + 0x70, g_ent_vaisseau);
    VOIR(tirer(F_LASER, v3(1, 0, 0)) < 0.1f, "portée par son vaisseau");
    refer_entite(g_arme_o + 0x70, nouvelle_entite(v3(0, 120, 0)));
    VOIR(tirer(F_LASER, v3(1, 0, 0)) > 3, "portée par un équipier, à 120 de là");
    g_etranger = 0;

    // le sous-marin : le jeu a la cible sans charge, ses torpilles la cherchent
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0, "l'Arwing, sans charge : rien");
    g_genre = F_VOL_SOUSMARIN;
    passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == rec_vise() && rec_vise(), "le sous-marin : tout de suite");
    passer(100, kRien);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0, "et rendue");
    g_genre = F_VOL_ARWING;

    // couper l'option en plein verrouillage rend tout au jeu
    EC(g_etat_o + 0xc4, float) = 1;
    passer(200, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == rec_vise() && rec_vise(), "charge : prêtée");
    regler(R_VERROU, 0), passer(100, tenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == 0 && !rec_vise(), "option coupée : rendue");
}

// Des ennemis dont les champs sont du bruit : rien ne doit planter
static void essai_bruit(void) {
    static const uint32_t noms[] = {0x9d90bf26, 0x7af65d16, 0x5fdf9fb7, 0x54dbb2d1, 0x56c12920, 0xfe17d836, 0x126b3379, 0x0617bded, 0x9c964784, 0xce38e0c1, 0x359e15aa, 0xf8dc824c, 0x63aa00c5,
                                    0xf8997459, 0xceeaea46, 0x35e96fe3, 0x23925e14, 0x269a3f45, 0x024abf75, 0x83314609, 0x870ae048, 0x80df952c, 0xc88328b9, 0xd4d4ceb7, 0xd8224cd8, 0x77777777};
    srand(11);
    for (int tour = 0; tour < 150; tour++) {
        remettre();
        regler(R_VERROU, 1 + rand() % 3), regler(R_SUIVI, rand() % 101), regler(R_FLECHIR, rand() % 21), regler(R_PARTIES, rand() & 1), regler(R_RALENTI, rand() % 3);
        for (int i = 0; i < 20; i++) {
            const uint32_t nom = noms[(size_t)rand() % (sizeof noms / sizeof *noms)];
            const int boss = nom != 0x77777777 && (kEspeces[0].nom == nom || espece(adr(type_de(nom, "x", 1, kBase))) >= X_BOSS);
            uint8_t *o = ennemi(nom, i % 7 ? "x" : i % 2 ? "sn_boss" : "mc_boss_top.vscript_long_name", v3((float)(rand() % 9000), (float)(rand() % 4000 - 2000), (float)(rand() % 1000 - 500)), boss);
            const int ent = entite_n(EC(fiche(o) + 8, uint64_t));
            for (int k = 0; k < 6 && g_nents < NB - 4; k++) enfant(ent, nouvelle_entite(v3(100, 0, 0)));
            if (rand() & 1) boite(ent, rand() % 40, v3(NAN, 0, 0), v3(1e9f, -5, 0));
            for (int k = 0x5c; k < 0xb00; k += 4)
                if ((k < 0x84 || k > 0xf4) && rand() % 3 == 0) EC(o + k, uint32_t) = rand() & 1 ? (uint32_t)rand() % 60 : (uint32_t)rand() * 7919u;
            if (rand() & 1) { float x[3] = {NAN, INFINITY, 1e30f}; memcpy(o + 0x84, x, 12); }
            if (rand() % 4 == 0) EC(o + 0xa0, float) = NAN;
        }
        for (int k = rand() % 4; k > 0; k--) {
            const float x = (float)(rand() % 5000), y = (float)(rand() % 3000 - 1500);
            mur(v3(x, y, -2000), v3(x + 200, y + 400, 2000));
        }
        for (int k = 0; k < 30; k++) {
            if (g_ncomps > 10 && rand() % 4 == 0) EC(g_comps + 0x58 * (10 + rand() % (g_ncomps - 10)) + 0x44, int32_t) = 0;
            g_etranger = rand() % 9 == 0, g_pause = rand() % 15 == 0;
            passer(20, (Mains){.boutons = (uint64_t)rand() & 0xffff, .rx = rand() % 65535 - 32767, .ry = rand() % 65535 - 32767, .lx = rand() % 65535 - 32767});
            if (rand() % 3 == 0) tirer(F_LASER + rand() % 4, v3(1, 0, 0));
            if (k % 10 == 0) peindre("bruit");
        }
    }
    g_pause = g_etranger = 0;
}

int main(int n, char **v) {
    g_dossier = n > 1 && *v[1] ? v[1] : NULL;   // « "" 2 » : un quart des essais, sans images
    g_mem = mmap(NULL, MAIN_TAILLE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    g_ents = calloc(NB, 0xb8), g_comps = calloc(NB, 0x58), g_liens = calloc(NB, 16), g_moteur = calloc(1, 0x200), g_appli = calloc(1, 0x2000), g_vm = calloc(1, 0x100);
    for (int f = 0; f < F_NB; f++) memcpy(g_mem + kFonctions[f].adresse, kFonctions[f].debut, 16);
    strcpy((char *)g_mem + TYPE_ENNEMI, "enemy_base.vscript"), strcpy((char *)g_mem + VARIABLE_VITESSE, "sim.speed_factor");
    strcpy((char *)g_mem + kProprietes[P_CIBLE].nom, "DBG_target"), strcpy((char *)g_mem + kProprietes[P_STICK].nom, "move_input");
    strcpy((char *)g_mem + kProprietes[P_STICK_AJUSTE].nom, "move_input_adjusted");
    strcpy((char *)g_mem + kPanneaux[0], "HUD_Top_Left_Panel"), strcpy((char *)g_mem + kPanneaux[6], "HUD_Bottom_Left_Panel");
    strcpy((char *)g_mem + kPanneaux[8], "HUD_Bottom_Right_Panel"), strcpy((char *)g_mem + MONTRER, "show_panel");
    strcpy((char *)g_mem + kProprietes[P_VISIBLE].nom, "visible"), strcpy((char *)g_mem + kProprietes[P_PIVOT].nom, "pivot_position");
    uint8_t *h = calloc(1, 0x40);
    EC(g_mem + 0xf0ac058, uint64_t) = adr(g_moteur), EC(g_moteur + 0xd0, uint64_t) = adr(g_ents), EC(g_moteur + 0xd8, uint64_t) = adr(g_comps);
    EC(g_moteur + 0xe8, uint64_t) = adr(h), EC(h + 0x38, uint64_t) = adr(g_liens);
    EC(g_vm + 0x30, uint64_t) = adr(g_appli), EC(g_appli + 0xa20, uint64_t) = adr(calloc(1, 64));
    EC(g_appli + 0x147c, float) = 1 / 60.0f, EC(g_appli + 0x1484, float) = 1, EC(g_appli + 0x148c, float) = 1;
    g_ctx = adr(g_vm);

    const char *message = NULL;
    // une fonction qui n'est pas celle attendue : la visée seule est retirée
    g_mem[kFonctions[F_BOMBE].adresse] ^= 1;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && !g_vise_sure && g_ralenti_sur, "autre version du jeu : %d %d", g_vise_sure, g_ralenti_sur);
    for (int i = 0; i < g_nrempl; i++) VOIR(g_rempl[i].fn != sur_vol && g_rempl[i].fn != sur_tir, "visée retirée, mais ses remplacements sont là");
    g_mem[kFonctions[F_BOMBE].adresse] ^= 1;
    g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_ralenti_sur, "chargé : %d %d", g_vise_sure, g_ralenti_sur);
    VOIR(!reglage(R_VERROU) && !reglage(R_RALENTI), "éteints au départ");

    const int partie = n > 2 ? atoi(v[2]) : 0;   // 0 : tout ; de 1 à 4 : un quart, pour les lancer ensemble
    if (!partie || partie == 1) essai_eteint(), essai_verrou(), essai_vue(), essai_champ(), essai_table(), essai_choc();
    if (!partie || partie == 2) essai_canyon();
    if (!partie || partie == 3) essai_obstacles(), essai_sans_suivre(), essai_aide(), essai_automatique(), essai_tirs(), essai_boss(), essai_ralenti(), essai_marque(), essai_relectures(), essai_bruit();
    if (!partie || partie == 4) {   // comme il est construit : ce qui ne tient pas au suivi doit tenir aussi
        g_suivre = AIDE;
        essai_verrou(), essai_tirs(), essai_boss(), essai_ralenti(), essai_marque(), essai_relectures(), essai_bruit();
    }
    (void)g_mots_tires;
    printf("greffon : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
