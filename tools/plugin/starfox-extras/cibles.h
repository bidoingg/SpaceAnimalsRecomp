// cibles.h : ce que la visée peut prendre pour cible, lu dans le jeu. Inclus une fois, par starfox_extras.c, après ses
// fonctions d'accès au jeu (moteur, resoudre, lire64...) ; appelé depuis un gestionnaire de script, sur le fil du jeu.
//
// Tout ennemi du jeu, jusqu'aux morceaux de boss et aux décors, est un composant dont le type descend de enemy_base. Une
// requête native du moteur les donne tous ; le type de chacun dit ce qu'il est (kEspeces, et les types dont il descend).
// Rien n'est écrit dans le jeu ici.
//
// Une partie d'un ennemi est une boîte de collision qui porte un numéro : celui que le jeu reçoit quand un tir la touche.
// Aucun chasseur ordinaire n'en a plusieurs qui comptent ; les boss, presque tous. Quelle partie se laisse blesser, et
// quand, est écrit dans le script de chaque boss : parties() en garde les conditions, une par boss.
//
// Décalages du build a7730d0f (« 2.0.0 » pour l'API), trouvés dans les scripts compilés.
#ifndef CIBLES_H
#define CIBLES_H

#define CIBLES_MAX 160
#define TOUT_LE_BOSS 99    // le numéro de partie d'un boss pris en entier : visé en un point, celui que rend .boite
#define REQUETE_MAX 4096   // enemy_base : tous les ennemis placés, ceux qui dorment aussi, les bonus, les déclencheurs

// -------------------------------------------------------------------------------------------------------- lire le jeu

// Une adresse plausible du jeu : ce fichier suit des pointeurs que rien ne garantit, d'un objet qui peut disparaître
static int bonne(uint64_t a) { return a >= 0x10000 && a < 0x800000000000ull && !(a & 7); }
static int32_t lire_i(uint64_t a) { return *(const int32_t *)sar_guest_ptr(a); }
static uint32_t lire_u(uint64_t a) { return *(const uint32_t *)sar_guest_ptr(a); }
static uint32_t lire_u16(uint64_t a) { return *(const uint16_t *)sar_guest_ptr(a); }
static uint32_t lire_o(uint64_t a) { return *(const uint8_t *)sar_guest_ptr(a); }
static float lire_f(uint64_t a) { return *(const float *)sar_guest_ptr(a); }
static V3 lire_v(uint64_t a) { return v3(lire_f(a), lire_f(a + 4), lire_f(a + 8)); }

// Un composant est désigné par sa fiche : l'objet, l'entité qui le porte, et une génération qui change quand la fiche
// resert. Rend l'objet, ou 0 s'il n'est plus là.
static uint64_t objet_de(uint64_t fiche, int32_t gen) {
    if (!bonne(fiche) || lire_i(fiche + 0x40) != gen || lire_i(fiche + 0x44) != -1) return 0;
    const uint64_t o = lire64(fiche);
    return bonne(o) && bonne(lire64(o)) ? o : 0;
}
static uint64_t entite_de(uint64_t fiche) {
    const uint64_t e = lire64(fiche + 8);
    return bonne(e) ? e : 0;
}
// L'objet désigné par une référence rangée dans `chez` à ce décalage ; *fiche : la sienne (peut être NULL)
static uint64_t objet_lie(SarCpu *c, uint64_t vm, uint64_t chez, uint32_t champ, uint64_t *fiche) {
    Valeur v;
    int32_t gen;
    memcpy(&v, sar_guest_ptr(chez + champ), sizeof v);
    if (v.o[16] != 0x12 || !resoudre(c, vm, chez, &v)) return 0;
    const uint64_t f = lire64((uint64_t)(uintptr_t)v.o);
    memcpy(&gen, v.o + 8, sizeof gen);
    if (fiche) *fiche = f;
    return objet_de(f, gen);
}

// Une liste d'un script : son champ mène à un en-tête (valeurs, nombre), chaque valeur fait 24 octets, type compris.
typedef struct { uint64_t valeurs; int n; } Liste;
static Liste liste(uint64_t o, uint32_t champ) {
    const uint64_t v = o + champ;
    const uint32_t type = lire_o(v + 0x10);
    if ((type != 0x14 && type != 0x15) || lire_o(v + 0xa) != 3) return (Liste){0};
    const uint64_t t = o + lire_u16(o + 0x14) + (uint64_t)((int64_t)(int16_t)lire_u16(v) * 0x18);
    if (!bonne(t)) return (Liste){0};
    const Liste l = {lire64(t), lire_i(t + 8)};
    return bonne(l.valeurs) && l.n > 0 && l.n <= 1024 ? l : (Liste){0};
}
static int element(Liste l, int i) {
    return i >= 0 && i < l.n && lire_o(l.valeurs + 24u * (uint32_t)i + 0x10) == 1 ? lire_i(l.valeurs + 24u * (uint32_t)i) : 0;
}
static float element_f(Liste l, int i) {
    return i >= 0 && i < l.n && lire_o(l.valeurs + 24u * (uint32_t)i + 0x10) == 4 ? lire_f(l.valeurs + 24u * (uint32_t)i) : 0;
}

static Valeur valeur_entite(uint64_t entite) {
    struct { uint64_t e; int32_t gen; } r = {entite, lire_i(entite + 0x50)};
    return valeur(0x13, &r, 12);
}
static int position(SarCpu *c, uint64_t vm, uint64_t entite, V3 *p) {
    const Valeur e = valeur_entite(entite);
    Valeur r;
    moteur(c, F_POSITION, vm, &e, &r);
    memcpy(p, r.o, sizeof *p);
    return r.o[16] == 6 && fini(*p);
}
// Un point donné dans le repère d'une entité, dans celui du monde ; *taille : la moyenne de ses trois échelles
static int repere(SarCpu *c, uint64_t vm, uint64_t entite, V3 *p, Q4 *q, V3 *s) {
    const Valeur e = valeur_entite(entite);
    Valeur r;
    if (!position(c, vm, entite, p)) return 0;
    moteur(c, F_ROTATION, vm, &e, &r);
    if (r.o[16] != 7) return 0;
    memcpy(q, r.o, sizeof *q);
    moteur(c, F_ECHELLE, vm, &e, &r);
    memcpy(s, r.o, sizeof *s);
    static int dit;
    if (g_trace && !dit++) api->log("check scale: tag %d, (%.3f, %.3f, %.3f)", r.o[16], s->x, s->y, s->z);
    const float a[3] = {fabsf(s->x), fabsf(s->y), fabsf(s->z)};
    for (int i = 0; i < 3; i++)
        if (!(a[i] > 0.01f && a[i] < 100)) *s = v3(1, 1, 1);   // pas une échelle
    return 1;
}
static int placer(SarCpu *c, uint64_t vm, uint64_t entite, V3 local, V3 *p, float *taille) {
    Q4 q;
    V3 s;
    if (!repere(c, vm, entite, p, &q, &s)) return 0;
    *p = plus(*p, q_tourner(q, v3(s.x * local.x, s.y * local.y, s.z * local.z)));
    *taille = (fabsf(s.x) + fabsf(s.y) + fabsf(s.z)) / 3;
    return fini(*p);
}

// -------------------------------------------------------------------------------------------------------- les espèces

enum {   // ce qu'est un ennemi, pour la visée
    X_RIEN,        // à laisser tranquille : décor, bonus, ami, déclencheur, bouclier que rien n'entame
    X_PETIT,       // une cible d'un seul morceau
    X_MOTIF,       // enemy_small_patterned : presque tous les ennemis ordinaires ; leur genre est dans chno
    X_LOUP, X_KATINA, X_MARQUE,   // chasseurs d'as ; ceux de Katina, des deux camps ; cible sans hauteur de visée
    X_ROCHE, X_PORTE, X_LEVIER, X_TOUR, X_WAGON, X_LOCOMOTIVE, X_MECHBETH,
    X_BOSS,        // un boss sans rien de noté
    X_GRANGA, X_PORTEUR, X_CREUSEUR, X_SHOGUN, X_SPYBORG, X_SOUCOUPE, X_BOLSE, X_GOLEMECH, X_ANDROSS, X_CERVEAU, X_GORGON,
    X_SARUMARINE, X_GORAS, X_VULCAIN, X_BACOON
};
// Le nom d'un type, haché par le jeu -> l'espèce. Le premier trouvé l'emporte, du type lui-même vers ses ancêtres.
static const struct { uint32_t nom; uint8_t x; } kEspeces[] = {
    {0x9d90bf26, X_GRANGA}, {0x7af65d16, X_PORTEUR}, {0x5fdf9fb7, X_CREUSEUR}, {0x54dbb2d1, X_SHOGUN}, {0x56c12920, X_SPYBORG},
    {0xfe17d836, X_SOUCOUPE}, {0x126b3379, X_BOLSE}, {0x0617bded, X_GOLEMECH}, {0x9c964784, X_ANDROSS}, {0xce38e0c1, X_CERVEAU},
    {0x359e15aa, X_GORGON}, {0xf8dc824c, X_SARUMARINE}, {0x63aa00c5, X_GORAS}, {0xf8997459, X_BACOON},
    {0xceeaea46, X_LOCOMOTIVE}, {0x35e96fe3, X_WAGON}, {0x23925e14, X_TOUR}, {0x269a3f45, X_PORTE}, {0x024abf75, X_LEVIER},
    // les trois soutes du porteur, trouvées à travers lui ; des bases et des boucliers sans rien à blesser ; Great Fox
    {0x404c1872, X_RIEN}, {0x696c9de2, X_RIEN}, {0x396252b5, X_RIEN}, {0xd56351d6, X_RIEN}, {0xa2b5d040, X_RIEN},
    {0x5e62bc1a, X_RIEN}, {0x18f74d5c, X_RIEN}, {0xe6d13446, X_RIEN}, {0x78e8237a, X_RIEN}, {0xb3b9b57c, X_RIEN},
    // le chef d'orchestre de Star Wolf, une base du cerveau d'Andross
    {0x5ead1b7b, X_RIEN}, {0xda3a95dd, X_RIEN},
    // l'escadrille, le ravitaillement
    {0x0a51ade9, X_RIEN}, {0xb1c6c5ae, X_RIEN}, {0x8339cfde, X_RIEN}, {0x08352e80, X_RIEN}, {0xe4e452e8, X_RIEN},
    // des menaces auxquelles les auteurs n'ont pas donné de hauteur de visée : Aquas, Zoness, Titania, Macbeth, Secteur Z
    {0xdced765d, X_MARQUE}, {0xb0e288bf, X_MARQUE}, {0xd721aa22, X_MARQUE}, {0x53a49694, X_MARQUE}, {0xa1f03d79, X_MARQUE},
    {0xe205b054, X_MARQUE}, {0x286e0fb9, X_MARQUE}, {0x5c149cc1, X_MARQUE}, {0x86741e6c, X_MARQUE}, {0xf158e45c, X_MARQUE},
    {0xd4d4ceb7, X_MARQUE}, {0xed0121f7, X_MARQUE}, {0x70fb49ca, X_MARQUE}, {0xd4ac6244, X_MARQUE}, {0xb61ddbdf, X_MARQUE},
    {0x3e7a69a1, X_MARQUE}, {0x5cfe4421, X_MARQUE}, {0x6163050d, X_MARQUE}, {0x3bedd429, X_MARQUE}, {0x64bc4920, X_MARQUE},
    {0xce1f2c7a, X_MARQUE}, {0x98af2711, X_MARQUE},
    // astéroïdes, roches de lave
    {0xd8224cd8, X_ROCHE}, {0xc18d40f1, X_ROCHE}, {0x35b396b9, X_RIEN}, {0xb7c84bd2, X_ROCHE}, {0xae6747fb, X_ROCHE},
    {0x30c76457, X_ROCHE}, {0x98c1e33e, X_ROCHE}, {0xe76556a1, X_ROCHE},
    // les grandes familles
    {0x83314609, X_KATINA}, {0x870ae048, X_LOUP}, {0x80df952c, X_MOTIF}, {0x1c91c4bb, X_BOSS}, {0x8ed78914, X_PETIT},
};
static int nom_connu(uint32_t nom) {
    for (size_t i = 0; i < sizeof kEspeces / sizeof *kEspeces; i++)
        if (kEspeces[i].nom == nom) return kEspeces[i].x;
    return -1;
}
// Deux boss dont le nom haché n'est écrit nulle part dans les données : reconnus en toutes lettres.
static int nommee(uint64_t type, const char *nom) {
    const uint64_t s = lire_o(type + 0x13) & 0x60 ? lire64(type + 0x18) : type + 0x14;
    const size_t n = strlen(nom);
    if (s < 0x10000 || s >= 0x800000000000ull || strncmp(sar_guest_ptr(s), nom, n)) return 0;
    const char fin = *(const char *)sar_guest_ptr(s + n);
    return !fin || fin == '.';
}
static const char *nom_type(uint64_t type) {
    const uint64_t s = lire_o(type + 0x13) & 0x60 ? lire64(type + 0x18) : type + 0x14;
    return s >= 0x10000 && s < 0x800000000000ull ? (const char *)sar_guest_ptr(s) : "?";
}
static int espece(uint64_t type) {
    static struct { uint64_t type; uint32_t nom; uint8_t x; } vues[256];   // un seul fil à la fois : g_viseur_libre
    const uint32_t nom = lire_u(type + 0x30);
    const uint32_t k = (uint32_t)(type >> 4) * 2654435761u >> 24;
    if (vues[k].type == type && vues[k].nom == nom) return vues[k].x;
    int x = nom_connu(nom);
    if (x < 0 && nommee(type, "sn_boss")) x = X_VULCAIN;
    if (x < 0 && nommee(type, "mc_boss_top")) x = X_MECHBETH;
    if (x < 0) {   // la liste de ses types : le sien et tous ses ancêtres
        const uint64_t l = lire64(type + 0x128);
        const int n = lire_i(type + 0x130);
        int rang = (int)(sizeof kEspeces / sizeof *kEspeces);
        for (int i = 0; l && !(l & 3) && i < n && i < 32; i++)
            for (int j = 0; j < rang; j++)
                if (kEspeces[j].nom == lire_u(l + 4u * (uint32_t)i)) rang = j;
        x = rang < (int)(sizeof kEspeces / sizeof *kEspeces) ? kEspeces[rang].x : X_RIEN;
    }
    vues[k].type = type, vues[k].nom = nom, vues[k].x = (uint8_t)x;
    static int dites;
    if (g_trace && dites < 300) {
        dites++, api->log("check kind %08x %.40s: %d", nom, nom_type(type), x);
    }
    return x;
}

// Les ennemis ordinaires (X_MOTIF) : amis, éléments sans collision et obstacles à part, un genre auquel les auteurs ont
// donné une hauteur de visée est une cible ; sans elle, seulement ceux-ci : croiseurs, mines, roquettes, canons, missiles.
static int motif_visable(int genre, float hauteur, float *malus) {
    static const uint8_t jamais[] = {2, 7, 40, 43, 56, 59, 60, 63, 71, 78, 81, 85, 86, 87, 100, 101};
    static const uint8_t quand_meme[] = {17, 20, 22, 30, 31, 33, 77};
    for (size_t i = 0; i < sizeof jamais; i++)
        if (genre == jamais[i]) return 0;
    if (genre == 13 || genre == 61 || genre == 62 || genre == 65 || genre == 95 || genre == 97) return *malus = 0.6f, fabsf(hauteur) > 0.001f;   // astéroïdes
    if (fabsf(hauteur) > 0.001f) return 1;
    *malus = 0.25f;
    for (size_t i = 0; i < sizeof quand_meme; i++)
        if (genre == quand_meme[i]) return 1;
    return 0;
}

// Où viser, dans le repère de l'ennemi (devant, à gauche, en haut), quand ce n'est ni son centre ni sa hauteur de visée
static const struct { uint32_t nom; int genre; V3 ou; float rayon; } kPoints[] = {
    {0x80df952c, 17, {649, 0, 509}, 170},   // la passerelle du croiseur : sa coque ne craint que les bombes
    {0x80df952c, 67, {250, 0, -34}, 120},   // le seul côté du robot retourneur qui ne soit pas blindé
    {0xd4d4ceb7, -1, {0, 0, -205}, 130},    // la grue de Zoness
    {0x3e7a69a1, -1, {0, 0, 83}, 110},      // le marteau de Titania
    {0x024abf75, -1, {-3, 0, 168}, 90},     // l'aiguillage de Macbeth
};
static int a_un_point(uint32_t nom, int genre) {   // son rang dans cette table, plus un ; 0 : il n'y est pas
    for (int i = 0; i < (int)(sizeof kPoints / sizeof *kPoints); i++)
        if (kPoints[i].nom == nom && kPoints[i].genre == genre) return i + 1;
    return 0;
}

// ------------------------------------------------------------------------------------------------- les boîtes, les parties

// Le numéro et la demi-taille d'une forme de collision sont des constantes de son type, derrière l'objet (+0x30).
static int numero_forme(uint64_t forme, uint32_t nom) {
    const uint64_t k = lire64(forme + 0x30);
    const uint32_t ou = nom == 0xbc0506e9 || nom == 0x38ee9800 || nom == 0x0c5e57a3 ? 0x258   // boîte, sphère, cylindre
                        : nom == 0x45ac1e41                                         ? 0x288   // capsule
                        : nom == 0x91fbbf2a                                         ? 0x2a0   // maillage
                        : nom == 0x37ea3775                                         ? 0x270   // maillage convexe
                                                                                    : 0;
    if (!ou || !bonne(k)) return -1;
    return lire_o(k + ou + 0x10) == 1 ? lire_i(k + ou) : 0;
}
// Le centre d'une forme dans le monde, et le rayon de ce qu'on en voit
static int centre_forme(SarCpu *c, uint64_t vm, uint64_t forme, V3 *p, float *rayon) {
    const uint64_t fiche = lire64(forme + 8), k = lire64(forme + 0x30);
    const uint64_t entite = bonne(fiche) ? entite_de(fiche) : 0;
    float t;
    if (!entite || !placer(c, vm, entite, lire_v(forme + 0xa0), p, &t)) return 0;
    V3 d = v3(80, 80, 80);
    if (bonne(k) && lire_u(lire64(forme) + 0x30) == 0xbc0506e9 && lire_o(k + 0x238) == 6) d = lire_v(k + 0x228);
    const float grand = fmaxf(d.x, fmaxf(d.y, d.z)), petit = fminf(d.x, fminf(d.y, d.z));
    *rayon = borne((d.x + d.y + d.z - grand - petit) * t, 45, 450);   // la médiane : une boîte longue se voit par le bout
    return isfinite(*rayon);
}
// La boîte d'un boss qui porte un de ces numéros : le moteur les lui range dans une liste, par numéro.
static uint64_t boite_boss(uint64_t boss, int de, int a) {
    const Liste l = liste(boss, 0x3a0);
    for (int i = de; i <= a && i < l.n; i++) {
        const uint64_t v = l.valeurs + 24u * (uint32_t)i;
        if (lire_o(v + 0x10) != 0x12) continue;
        const uint64_t b = objet_de(lire64(v), lire_i(v + 8));
        if (b && lire_o(b + 0x64)) return b;
    }
    return 0;
}
// Les autres ennemis n'ont pas de liste : leurs formes sont sur les entités d'en dessous, parcourues étage par étage.
static int formes(uint64_t entite, int numero, uint64_t *sortie, int max) {   // numero -1 : toutes. Rend combien
    const uint64_t e = lire64(g_main + 0xf0ac058);
    if (!bonne(e)) return 0;
    const uint64_t entites = lire64(e + 0xd0), composants = lire64(e + 0xd8), h = lire64(e + 0xe8);
    const uint64_t liens = bonne(h) ? lire64(h + 0x38) : 0;
    if (!bonne(entites) || !bonne(composants) || !bonne(liens) || entite < entites || (entite - entites) % 0xb8) return 0;
    const uint64_t rang = (entite - entites) / 0xb8;
    if (rang >= 0xffff) return 0;
    uint16_t file[160];
    int n = 0, trouvees = 0;
    file[n++] = (uint16_t)rang;
    for (int i = 0; i < n; i++) {
        const uint64_t x = entites + 0xb8ull * file[i], l = lire64(x + 0x70);
        const int m = lire_i(x + 0x78);
        for (int j = 0; bonne(l & ~7ull) && j < m && j < 64; j++) {
            const uint64_t f = composants + 0x58ull * lire_u16(l + 2u * (uint32_t)j), o = objet_de(f, lire_i(f + 0x40));
            if (!o) continue;
            const int no = numero_forme(o, lire_u(lire64(o) + 0x30));
            if (no < 0 || (numero >= 0 && no != numero) || !lire_o(o + 0x64)) continue;
            sortie[trouvees++] = o;
            if (trouvees >= max) return trouvees;
        }
        uint32_t s = lire_u16(liens + 16ull * file[i] + 0xc);
        for (int garde = 0; s != 0xffff && n < (int)(sizeof file / sizeof *file) && garde < 128; garde++) {
            file[n++] = (uint16_t)s;
            s = lire_u16(liens + 16ull * s + 0xa);
        }
    }
    return trouvees;
}
static uint64_t forme_dessous(uint64_t entite, int numero) {
    uint64_t f;
    return numero >= 0 && formes(entite, numero, &f, 1) ? f : 0;
}

typedef struct {
    int16_t de, a;     // le numéro de la boîte (la première de ces deux bornes qui soit là)
    int vie;
    uint8_t ouverte;   // un tir y fait des dégâts en ce moment
    float malus;
    uint8_t bombe;     // seulement une bombe ou l'explosion d'un tir chargé
} Partie;
#define PARTIES_MAX 20

// Les parties d'un ennemi qui ne sont pas encore détruites. -1 : rien de noté sur lui, ou sa liste ne se lit pas.
static int parties(SarCpu *c, uint64_t vm, uint64_t o, int x, Partie *p) {
    const int etat = lire_i(o + 0x5c), vie = lire_i(o + 0x35c);
    int n = 0;
#define LUE(l) do { if (!(l).n) return -1; } while (0)
#define PARTIE(d, f, v, ouvre) do { const int v_ = (v); if (v_ > 0 && n < PARTIES_MAX) p[n++] = (Partie){(int16_t)(d), (int16_t)(f), v_, (ouvre) != 0, 0, 0}; } while (0)
    switch (x) {
    case X_GRANGA: {   // dos, bras, tête, jambes ; le dos le tue
        static const uint8_t ou[] = {29, 26, 27, 28, 24, 25};
        const Liste l = liste(o, 0x4b8);
        LUE(l);
        for (int i = 0; i < 6 && etat != 7; i++) PARTIE(i, i, element(l, ou[i]), 1);
        break;
    }
    case X_CREUSEUR: {   // sept cœurs derrière des trappes
        const Liste l = liste(o, 0x5d8), taille = liste(o, 0x620);
        LUE(l);
        for (int i = 0; i < 4; i++)
            PARTIE(i, i, element(l, i), etat >= 2 && etat <= 19 && (lire_o(o + 0x41f) & 1 || element_f(taille, i) > 0.5f));
        PARTIE(4, 4, element(l, 4), element_f(taille, 4) > 0.5f);
        PARTIE(5, 5, element(l, 5), etat >= 9 && element_f(taille, 5) > 0.8f);
        PARTIE(7, 7, element(l, 6), etat >= 9 && element_f(taille, 6) > 0.8f);
        break;
    }
    case X_SHOGUN: PARTIE(1, 1, vie, 1); break;
    case X_SPYBORG: {
        const float cou = lire_f(o + 0x414);
        const int phase = lire_i(o + 0x3d4);
        if (phase == 2) PARTIE(0, 0, vie, 1);
        else PARTIE(0, 0, lire_i(o + 0x3dc), phase == 1 && (cou < 45 || cou > 315));
        break;
    }
    case X_SOUCOUPE: {   // quatre trappes, puis le noyau
        const Liste l = liste(o, 0x510), angle = liste(o, 0x528);
        LUE(l);
        for (int i = 0; i < 4; i++) PARTIE(i, i, element(l, i), etat >= 6 && element_f(angle, i) > 5);
        if (etat >= 9) PARTIE(4, 7, lire_i(o + 0x3d8), 1);
        break;
    }
    case X_BOLSE: {
        const Liste l = liste(o, 0x410);
        LUE(l);
        for (int i = 0; i < 8; i++) PARTIE(i, i, element(l, i), etat == 2);
        break;
    }
    case X_GOLEMECH: {   // chaque membre a une ou deux boîtes ; il ne reste ensuite que le corps
        static const uint8_t de[] = {0, 2, 3, 5, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 27, 29, 33};
        const Liste l = liste(o, 0x5d0);
        LUE(l);
        if (etat >= 2) PARTIE(27, 28, vie, 1);
        for (int i = 0; i < 17 && etat < 2; i++) PARTIE(de[i], de[i + 1] - 1, element(l, i), i != 14 || etat != 0);
        break;
    }
    case X_ANDROSS: {
        const int droite = lire_i(o + 0x3e0), gauche = lire_i(o + 0x3e4), attaque = lire_i(o + 0x3ec);
        const int mains = droite >= 0 || gauche >= 0;   // à 0, une main tient encore : il faut un coup de plus
        PARTIE(2, 2, droite ? droite : 1, attaque == 0);
        PARTIE(3, 3, gauche ? gauche : 1, attaque == 0);
        for (int i = 0; i < 2; i++) {
            if (mains) PARTIE(i, i, lire_i(o + 0x3e8), etat >= 2 && etat <= 9);
            else PARTIE(i, i, vie, etat <= 10 && lire_f(o + 0x474) < 0.01f);
        }
        break;
    }
    case X_CERVEAU:   // ses yeux sont des ennemis à part, à abattre d'abord
        PARTIE(1, 2, vie, lire_i(o + 0x3dc) == 0 && lire_f(o + 0x418) >= 250 && etat < 10 && lire_i(o + 0x3ec) != 0);
        break;
    case X_GORGON: {   // les tentacules coque fermée, puis les sphères et l'œil
        const float coque = lire_f(o + 0x434);
        const Liste plasma = liste(o, 0x6a8), bras = liste(o, 0x708), pose = liste(o, 0x6c0);
        PARTIE(0, 0, vie, coque > 5 && lire_i(o + 0x410) == 0 && lire_f(o + 0x460) < 30);
        for (int i = 0; i < 3; i++) PARTIE(4 + i, 4 + i, element(plasma, i), coque > 5 && lire_i(o + 0x3d0) == 0);
        for (int i = 0; i < 3; i++) {   // dix boîtes par tentacule : au milieu
            const int k = element(pose, i);
            PARTIE(15 + 10 * i, 20 + 10 * i, element(bras, i), (etat == 4 || lire_i(o + 0x428)) && coque < 20 && k != 1 && k != 3);
        }
        break;
    }
    case X_SARUMARINE: {   // les tirs n'y font rien, sauf au corps : il faut des bombes
        const uint64_t v = objet_lie(c, vm, o, 0x3d0, NULL);
        if (!v) return -1;
        const int d = lire_i(v + 0x58), g = lire_i(v + 0x5c), cd = lire_i(v + 0x60), cg = lire_i(v + 0x64), grue = lire_i(v + 0x68);
        PARTIE(0, 0, lire_i(v + 0x54), etat == 3 || etat == 8);
        PARTIE(3, 3, d, etat == 3);
        PARTIE(4, 4, g, etat == 3);
        PARTIE(8, 8, cd, etat == 3);
        PARTIE(9, 9, cg, etat == 3);
        if (grue >= 2) PARTIE(7, 7, grue, etat == 5);
        for (int i = 0; i < n; i++) p[i].bombe = 1;
        const int corps = boite_boss(o, 2, 2) ? 2 : 5;   // 3 et 4 : les tuyaux
        PARTIE(corps, corps == 2 ? 2 : 6, vie, etat == 3 && d <= 0 && g <= 0 && cd <= 0 && cg <= 0 && grue <= 0);
        break;
    }
    case X_GORAS: {   // quatre mains, puis le cœur
        const Liste l = liste(o, 0x628);
        LUE(l);
        for (int i = 0; i < 4; i++) PARTIE(i, i, element(l, i), 1);
        PARTIE(85, 85, element(l, 4), lire_i(o + 0x3fc) != 0);
        break;
    }
    case X_VULCAIN: {
        const int garde = lire_i(o + 0x3d4), bd = lire_i(o + 0x3dc), bg = lire_i(o + 0x3e0);
        const int ouvert = !(garde == 0 || garde == 2 || garde == 3 || garde == 6 || (garde == 7 && etat == 2));
        PARTIE(2, 3, bd, ouvert);
        PARTIE(5, 6, bg, ouvert);
        PARTIE(8, 8, vie, ouvert && bd <= 0 && bg <= 0);
        break;
    }
    case X_BACOON: {   // sa coquille doit être ouverte ; les colonnes d'abord
        const int libre = lire_i(o + 0x428) == 0 && fabsf(lire_f(o + 0x430)) > 5, bouclier = lire_i(o + 0x3fc);
        PARTIE(18, 18, vie, libre && (bouclier > 0 ? etat >= 15 : etat == 15 && lire_i(o + 0x3d8) != 2));
        PARTIE(14, 14, lire_i(o + 0x3f0), libre && etat >= 14);
        PARTIE(15, 15, lire_i(o + 0x3ec), libre && etat >= 14);
        break;
    }
    case X_LOCOMOTIVE: {
        const uint64_t m = objet_lie(c, vm, o, 0x480, NULL);
        if (!m) return -1;
        PARTIE(0, 0, lire_i(m + 0x50), etat >= 2);
        PARTIE(1, 1, lire_i(m + 0x54), etat >= 2);
        break;
    }
    case X_WAGON: {
        const Liste l = liste(o, 0x5e8);
        LUE(l);
        for (int i = 0; i < l.n && i < 8; i++) PARTIE(i + 1, i + 1, element(l, i), 1);
        break;
    }
    default: return -1;
    }
#undef PARTIE
#undef LUE
    return n;
}

// ------------------------------------------------------------------------------------------------------------ recenser

typedef struct { Candidat *c; int n; const Verrou *garde; } Releve;
static void noter(Releve *r, Candidat k) {
    if (!fini(k.p)) return;
    if (r->n < CIBLES_MAX) r->c[r->n++] = k;
    else if (r->garde->actif && meme_cle(k.cle, r->garde->cle)) r->c[CIBLES_MAX - 1] = k;   // celle du moment, toujours
}

// detail : une cible par partie ; sinon une seule, sur la première qu'un tir blesse, ou à défaut sur la première
static void noter_parties(SarCpu *c, uint64_t vm, Releve *r, uint64_t fiche, int32_t gen, uint64_t o, const Partie *p, int n, int boss, int detail) {
    const int debut = r->n;
    for (int i = 0; i < n; i++) {
        uint64_t b = 0;
        if (boss) b = boite_boss(o, p[i].de, p[i].a);
        for (int k = p[i].de; !boss && !b && k <= p[i].a; k++) b = forme_dessous(entite_de(fiche), k);
        Candidat q = {.grand = boss, .cle = {fiche, gen, p[i].de}, .malus = p[i].ouverte ? p[i].malus : 1.5f, .vie = p[i].vie, .ferme = !p[i].ouverte, .bombe = p[i].bombe, .boite = p[i].de};
        if (!detail) q.cle.partie = TOUT_LE_BOSS;
        if (!detail && r->n > debut && (q.ferme || !r->c[debut].ferme)) continue;
        if (!b || !centre_forme(c, vm, b, &q.p, &q.rayon)) continue;
        if (!detail) r->n = debut;
        noter(r, q);
    }
}

// Ce que le vaisseau peut heurter : tout ce qui descend de enemy_base et porte une forme de collision, sauf ce qui n'a pas de
// corps (bonus, effets, déclencheurs) et l'escadrille.
static int solide(uint64_t type) {
    static const uint32_t sans[] = {0x4f0f82b7, 0xc5af6b08, 0x2dc6f842, 0xd019fc82, 0xa51b2ed9, 0xc056ecac, 0xfb5624b6, 0x135a0629, 0x25770453, 0x5ead1b7b, 0x0a51ade9};
    static struct { uint64_t type; uint32_t nom; int oui; } vus[256];
    const uint32_t nom = lire_u(type + 0x30), k = (uint32_t)(type >> 4) * 2654435761u >> 24;
    if (vus[k].type == type && vus[k].nom == nom) return vus[k].oui;
    const uint64_t l = lire64(type + 0x128);
    const int n = lire_i(type + 0x130);
    int oui = !nommee(type, "ac_little_fish");   // un décor vivant : les poissons d'Aquas
    for (int j = 0; j < (int)(sizeof sans / sizeof *sans); j++) {
        oui = oui && nom != sans[j];
        for (int i = 0; l && !(l & 3) && i < n && i < 32; i++) oui = oui && lire_u(l + 4u * (uint32_t)i) != sans[j];
    }
    vus[k].type = type, vus[k].nom = nom, vus[k].oui = oui;
    return oui;
}
typedef struct { uint64_t fiche; int32_t gen; V3 ici; } Obstacle;
static Obstacle g_obstacles[REQUETE_MAX];   // devant le vaisseau, relevés avec les cibles : la place ne manque jamais
static int g_nobstacles;
static void noter_obstacle(uint64_t f, int32_t gen, uint64_t o, uint64_t type, const Axe *axe) {
    if (lire_i(o + 0x3c) != 2 || g_nobstacles >= (int)(sizeof g_obstacles / sizeof *g_obstacles)) return;
    const V3 ici = v3(-lire_f(o + 0x84), -lire_f(o + 0x88), lire_f(o + 0x8c)), d = moins(ici, axe->o);
    if (!fini(ici) || scalaire(d, axe->d) < -600 || norme(d) > 4200) return;
    if (!solide(type) || (nommee(type, "enemy_small_patterned") && (lire_o(o + 0x496) & 1 || lire_i(o + 0x364) == 40))) return;
    g_obstacles[g_nobstacles++] = (Obstacle){f, gen, ici};
}

static void casse_zones(SarCpu *c, uint64_t vm, Releve *r, uint64_t entite, const Candidat *k, float hauteur, int p_no);   // casse.h
static void vrille_zones(SarCpu *c, uint64_t vm, Releve *r, uint64_t o, uint64_t entite, const Candidat *k, float hauteur);   // vrille.h
// Tous les ennemis que l'on peut viser depuis `axe`, et leurs parties. garde : la cible du moment, relevée où qu'elle soit.
static int recenser(SarCpu *c, uint64_t vm, const Axe *axe, const Verrou *garde, int par_parties, Candidat *sortie) {
    Releve r = {sortie, 0, garde};
    g_nobstacles = 0;
    static uint64_t fiches[REQUETE_MAX];   // un seul fil à la fois
    struct { uint64_t vm, e, nom; uint32_t type, zero; uint64_t rien[8], sortie; int32_t place, zero2; uint64_t fin; } q = {
        .vm = vm, .e = lire64(g_main + 0xf0ac058), .nom = g_main + 0xc1bb2d2, .type = 0x8bea816f, .sortie = (uint64_t)(uintptr_t)fiches, .place = REQUETE_MAX};
    _Static_assert(sizeof q == 0x78 && offsetof(__typeof__(q), sortie) == 0x60 && offsetof(__typeof__(q), place) == 0x68, "requête du moteur");
    if (!bonne(q.e)) return 0;
    const int total = (int32_t)(uint32_t)api->call(c, fonction(F_REQUETE), 1, (uint64_t)(uintptr_t)&q);
    const int n = total < 0 ? 0 : total > REQUETE_MAX ? REQUETE_MAX : total;
    static int dit_trop, dit_tous;
    if (total > REQUETE_MAX && !dit_trop++) api->log("targets: %d enemies in the game, only %d looked at", total, REQUETE_MAX);
    if (g_trace && !dit_tous++) {   // sans machine, la règle de visibilité du moteur ne s'applique pas
        static uint64_t autres[REQUETE_MAX];
        const uint64_t avec = q.vm, ou = q.sortie;
        q.vm = 0, q.sortie = (uint64_t)(uintptr_t)autres;
        const int tous = (int32_t)(uint32_t)api->call(c, fonction(F_REQUETE), 1, (uint64_t)(uintptr_t)&q);
        q.vm = avec, q.sortie = ou;
        api->log("check query: %d enemies seen from here, %d in all", total, tous);
    }
    int ote[6] = {0};   // (essais) écartés : sans intérêt, endormis, cachés, trop loin ou derrière, amis ou décor, sans place
    uint64_t loin_e = 0;
    V3 loin_p = {0};
    for (int i = 0; i < n; i++) {
        const uint64_t f = fiches[i];
        if (!bonne(f)) continue;
        const int32_t gen = lire_i(f + 0x40);
        const uint64_t o = objet_de(f, gen), ent = o ? entite_de(f) : 0;
        if (!ent) continue;
        const uint64_t type = lire64(o);
        const uint32_t nom = lire_u(type + 0x30);
        const int x = espece(type);
        if (x >= X_BOSS || lire_o(o + 0xf4) & 1) noter_obstacle(f, gen, o, type, axe);
        if (x == X_RIEN || lire_i(o + 0x3c) != 2) { ote[x != X_RIEN]++; continue; }   // 2 : en vie ; les autres dorment, arrivent ou meurent
        const int boss = x >= X_BOSS, prise = garde->actif && garde->cle.rec == f && garde->cle.gen == gen;
        if (!boss && !(lire_o(o + 0xf4) & 1)) { ote[2]++; continue; }       // caché

        const V3 ici = v3(-lire_f(o + 0x84), -lire_f(o + 0x88), lire_f(o + 0x8c));   // à 30 Hz : assez pour écarter
        const V3 d = moins(ici, axe->o);
        const float dist = norme(d);
        if (!fini(d) || (!boss && !prise && (dist > axe->portee * 1.2f || (dist > 2500 && ecart_angle(d, axe->d) > 80)))) {
            if (!ote[3]++) loin_e = ent, loin_p = ici;
            continue;
        }

        Candidat k = {.cle = {f, gen, -1}, .rayon = 70 * borne(lire_f(o + 0xac), 1, 3), .vie = lire_i(o + (boss ? 0x35c : 0x348))};
        const int genre = x == X_MOTIF ? lire_i(o + 0x364) : -1;
        const float hauteur = lire_f(o + 0xa0);
        const int p_no = x == X_LOUP ? lire_i(o + 0x344) : 10;
        if (x == X_MOTIF && (lire_o(o + 0x496) & 1 || !motif_visable(genre, hauteur, &k.malus))) { ote[4]++; continue; }
        if (p_no < 4 || p_no == 8 || p_no == 9 || (x == X_KATINA && lire_i(o + 0x368) == 1)) { ote[4]++; continue; }   // des amis
        k.grand = x >= X_TOUR;
        if (nom == 0xc88328b9 && lire_o(o + 0x51d) & 1) continue;                                      // Star Wolf, hors scène
        if (x == X_PETIT && fabsf(hauteur) < 0.001f) { ote[4]++; continue; }                                         // un décor
        if (x == X_MARQUE) k.malus = 0.2f;
        if (x == X_ROCHE) k.malus = 0.6f;
        if (x == X_ROCHE || x == X_MARQUE || x == X_PETIT || x == X_MOTIF) k.vie = 0;   // rien à montrer pour si peu

        if (x == X_PORTEUR) {   // trois soutes, des ennemis à part, puis la coque
            static const struct { uint16_t ref, angle; int8_t no; } soutes[] = {{0x460, 0x40c, 0}, {0x478, 0x404, 2}, {0x490, 0x408, 2}};
            int reste = 0;
            for (int s = 0; s < 3; s++) {
                uint64_t fs = 0;
                const uint64_t os = objet_lie(c, vm, o, soutes[s].ref, &fs);
                if (!os || lire_i(os + 0x5c) != 0 || lire_i(os + 0x35c) <= 0) continue;
                reste++;
                const Partie p = {soutes[s].no, soutes[s].no, lire_i(os + 0x35c), lire_f(o + soutes[s].angle) > 60, 0, 0};
                noter_parties(c, vm, &r, fs, lire_i(fs + 0x40), os, &p, 1, 1, 1);
            }
            if (reste) continue;
        }
        Partie p[PARTIES_MAX];
        const int np = x >= X_WAGON ? parties(c, vm, o, x, p) : -1;
        const int avant = r.n;
        if (np >= 0) noter_parties(c, vm, &r, f, gen, o, p, np, boss, par_parties);
        if (np == 0 || r.n > avant) continue;   // détruit, ou relevé partie par partie
        if (g_trace && x >= X_WAGON && x != X_BOSS && x != X_MECHBETH) {
            static uint32_t dits[16];
            int k2 = 0;
            while (k2 < 16 && dits[k2] && dits[k2] != nom) k2++;
            if (k2 < 16 && !dits[k2]) dits[k2] = nom, api->log("check parts of %08x: %s", nom, np < 0 ? "its list can't be read" : "no box found");
        }

        if (x == X_PORTE) {   // ses deux verrous : trois tirs l'ouvrent
            for (int s = 0; s < 2 && lire_i(o + 0x32c) < 3; s++) {
                float t;
                Candidat v = {.cle = {f, gen, s}, .rayon = 140, .malus = 0.6f};   // pas un ennemi : comme une roche, si le joueur la veut
                if (placer(c, vm, ent, v3(-125, s ? 135 : -135, 161), &v.p, &t)) noter(&r, v);
            }
            continue;
        }
        if (x == X_TOUR) {   // il compte en montant ; détruite, la tour reste là
            if (lire_i(o + 0x5c) != 0) continue;
            k.vie = 100 - k.vie;
        }
        if (x == X_BOSS && k.vie <= 0) continue;
        if ((boss || x == X_MECHBETH || x == X_LOCOMOTIVE || x == X_WAGON || x == X_MARQUE) && fabsf(hauteur) < 0.001f && !a_un_point(nom, genre)) {   // rien ne dit où le viser : sa première boîte
            uint64_t b = boss ? boite_boss(o, 0, 100) : 0;
            for (int s = 0; !boss && !b && s < 3; s++) b = forme_dessous(ent, s);
            if (b && centre_forme(c, vm, b, &k.p, &k.rayon)) {
                noter(&r, k);
                continue;
            }
        }
        const int s = a_un_point(nom, genre) - 1;
        float t;
        if (s >= 0 ? !placer(c, vm, ent, kPoints[s].ou, &k.p, &t) : !position(c, vm, ent, &k.p)) { ote[5]++; continue; }
        if (s >= 0) k.rayon = kPoints[s].rayon;
        else k.p.z += hauteur;   // comme get_target_position
        noter(&r, k);
        if (prise && nom == 0xc88328b9) casse_zones(c, vm, &r, ent, &k, hauteur, p_no);   // casse
        if (prise) vrille_zones(c, vm, &r, o, ent, &k, hauteur);                           // vrille : les ailes d'un chasseur ordinaire
    }
    if (g_trace) {
        static int dit = -1;
        if (r.n != dit) api->log("targets: %d enemies in the game, %d to choose from", total, r.n);
        dit = r.n;
        static uint64_t trie;
        const uint64_t t = maintenant_ms();
        if (t - trie >= 2000) {
            V3 q3 = {0};
            const int su = loin_e && position(c, vm, loin_e, &q3);
            api->log("check sorting: %d enemies: %d of no interest, %d asleep, %d hidden, %d too far or behind, %d friends or scenery, %d without a place, %d to choose from; "
                     "one too far: fields (%.0f, %.0f, %.0f), engine %d (%.0f, %.0f, %.0f), from (%.0f, %.0f, %.0f)", total, ote[0], ote[1], ote[2], ote[3], ote[4], ote[5], r.n,
                     loin_p.x, loin_p.y, loin_p.z, su, q3.x, q3.y, q3.z, axe->o.x, axe->o.y, axe->o.z);
            trie = t;
        }
    }
    return r.n;
}
// ------------------------------------------------------------------------------------------------------------- en vue ?

// Avant de verrouiller un tir chargé, le jeu tire un rayon du vaisseau à la cible ; le même ici, avec ses constantes, celles
// de vehicle_combat_controller. Rien de touché, ou la cible elle-même, ou à moins de 480 unités d'elle : elle est en vue.
#define TOUT_PRES 480.0f
static int g_regarde;       // les fonctions qu'il faut sont là
static uint32_t g_etape;    // les étapes du réticule, qu'une cible soit demandée ou non
static struct { int rayons, clairs, sans; uint32_t depuis; } g_vues;   // pour ce vaisseau : rayons vers une cible, ceux que rien n'arrête ; à ne pas croire ; début de la demande
static uint64_t g_attente, g_attente_max;   // (essais) ns passées à attendre la physique
// tour : la taille du vaisseau pour un décor, et un peu plus. sol : ses rayons autour de lui ne passent pas plus bas ; 0 : partout
typedef struct { Valeur masque, groupe; float tour, sol; } Regard;
// De ces ressources, physics.raycast ne lit que 32 bits, à +0x28. Celles du jeu sont vides chez le sous-marin, qui ne tire aucun
// rayon (cela voudrait dire « tout », son propre corps compris), et celles de l'Arwing (0x250) arrêtent aussi le rayon sur des
// boîtes invisibles, des déclencheurs (0x200) : les nôtres ne gardent que le décor (0x10) et les maillages (0x40). Les formes
// simples des ennemis et des roches (0x4) sont lues à part.
static Valeur filtre_rayon(int i) {
    static struct { uint32_t avant[10], bits, apres[13]; } f[2] = {{.bits = 0x50}, {.bits = 0x20}};
    _Static_assert(offsetof(__typeof__(f[0]), bits) == 0x28, "ressource d'un rayon");
    const uint64_t p = (uint64_t)(uintptr_t)&f[i];
    return valeur(0x11, &p, 8);
}
static int regard_de(uint64_t combat, Regard *g) {
    const uint64_t k = combat ? lire64(combat + 0x30) : 0;
    if (!g_regarde || !bonne(k) || lire_o(k + 0x2f8) != 0x11 || lire_o(k + 0x310) != 0x11) return 0;
    g->masque = filtre_rayon(0), g->groupe = filtre_rayon(1), g->tour = g->sol = 0;
    return 1;
}
// (essais) Le filtre d'un rayon : les 32 bits de cette ressource, tenue par une poignée si l'adresse est impaire, ou l'octet +9 mis
static void dire_filtre(uint64_t a, uint32_t x) {
    const uint64_t brut = lire64(a);
    uint64_t p = brut & ~1ull;
    const int poignee = brut & 1 || lire_o(a + 9) & 1;
    if (poignee && bonne(p)) p = lire64(p);
    if (bonne(p)) api->log("check rays: +%x %llx, byte +9 %d, %s, bits %08x", x, (unsigned long long)brut, lire_o(a + 9), poignee ? "a handle" : "direct", lire_u(p + 0x28));
    else api->log("check rays: +%x %llx, byte +9 %d, nothing", x, (unsigned long long)brut, lire_o(a + 9));
}
// Comme les scripts du jeu : la physique de cette étape doit avoir fini avant le premier rayon.
static void attendre_physique(SarCpu *c, uint64_t vm) {
    static uint32_t quand;
    if (quand == g_etape) return;
    Valeur rien;
    const uint64_t t = maintenant_ns();
    moteur(c, F_PHYSIQUE, vm, NULL, &rien);
    const uint64_t d = maintenant_ns() - t;
    g_attente += d, g_attente_max = d > g_attente_max ? d : g_attente_max;
    quand = g_etape;
}
// Ce composant de collision est-il un morceau de cet ennemi ?
static int est_a_lui(uint64_t touche, Cle k) {
    const uint64_t o = objet_de(k.rec, k.gen);
    uint64_t f[48];
    if (!o || !touche) return 0;
    if (touche == k.rec) return 1;
    for (int i = formes(entite_de(k.rec), -1, f, 48) - 1; i >= 0; i--)
        if (lire64(f[i] + 8) == touche) return 1;
    const Liste l = espece(lire64(o)) >= X_BOSS ? liste(o, 0x3a0) : (Liste){0};
    for (int i = 0; i < l.n; i++)
        if (lire_o(l.valeurs + 24u * (uint32_t)i + 0x10) == 0x12 && lire64(l.valeurs + 24u * (uint32_t)i) == touche) return 1;
    return 0;
}
typedef struct { V3 p; float marge; Cle cle; } But;
static But but_de(V3 p, float rayon, float marge, Cle cle) { return (But){p, fmaxf(2 * rayon, marge), cle}; }
// Rien entre ces deux points, sinon la cible ou ce qui la touche ? *ou, *qui : ce que le rayon a rencontré, et où
static int degage(SarCpu *c, uint64_t vm, const Regard *g, V3 de, V3 a, const But *but, V3 *ou, uint64_t *qui) {
    static const uint32_t non;
    const Valeur args[7] = {valeur(6, &de, sizeof de), valeur(6, &a, sizeof a), g->masque, g->groupe, valeur(3, &non, 4), valeur(3, &non, 4), valeur(3, &non, 4)};
    Valeur touche, p;
    moteur(c, F_RAYON, vm, args, &touche);
    *ou = a, *qui = 0;
    if (touche.o[16] != 0x11 || !lire64((uint64_t)(uintptr_t)touche.o)) return 1;
    moteur(c, F_RAYON_OU, vm, &touche, &p);
    if (p.o[16] != 6) return 1;
    memcpy(ou, p.o, sizeof *ou);
    moteur(c, F_RAYON_QUI, vm, &touche, &p);
    if (p.o[16] == 0x12) *qui = lire64((uint64_t)(uintptr_t)p.o);
    return !fini(*ou) || norme(moins(*ou, but->p)) <= but->marge || est_a_lui(*qui, but->cle);
}
// (essais) Le nom de ce qu'un rayon a rencontré
static const char *nom_de(uint64_t fiche) {
    const uint64_t o = bonne(fiche) ? objet_de(fiche, lire_i(fiche + 0x40)) : 0;
    return o ? nom_type(lire64(o)) : "?";
}
// Pour chaque candidat : quelque chose le cache-t-il ? La cible du moment à chaque étape, les autres à tour de rôle.
static void regarder(SarCpu *c, uint64_t vm, uint64_t combat, const Axe *axe, const Verrou *v, Candidat *k, int n) {
    typedef struct { Cle cle; uint32_t quand; int cachee; } Vue;
    static Vue vues[256];   // plus que de candidats : une place qui sert encore n'est jamais la plus vieille
    enum { NB = sizeof vues / sizeof *vues };
    Regard g;
    int ici[CIBLES_MAX], neufs = 24, revus = 4;   // par étape : jamais vus, déjà vus
    if (!n || !regard_de(combat, &g)) return;
    for (int i = 0; i < n; i++) {
        ici[i] = -1;
        for (int j = 0; j < NB && !k[i].grand; j++)   // ce qui a été vu avant cet appui ne vaut plus rien
            if (vues[j].cle.rec && g_etape - vues[j].quand < 60 && g_etape - vues[j].quand <= g_etape - g_vues.depuis && meme_cle(vues[j].cle, k[i].cle)) ici[i] = j;
    }
    for (;;) {
        int b = -1;
        float s = 0;
        for (int i = 0; i < n; i++) {
            const V3 d = moins(k[i].p, axe->o);
            const float l = norme(d), angle = ecart_angle(d, axe->d);
            const int elle = v->actif && meme_cle(k[i].cle, v->cle);
            if (k[i].grand || l < 200 || (!elle && (l > axe->portee || angle > (axe->rails ? 50 : 75)))) continue;
            const uint32_t vieux = ici[i] < 0 ? 0 : g_etape - vues[ici[i]].quand;
            const float presse = ici[i] >= 0 && !vieux ? 0 : elle ? 1000 : ici[i] < 0 ? (neufs > 0 ? 500 - angle : 0) : vieux >= 6 && revus > 0 ? (float)vieux : 0;
            if (presse > s) s = presse, b = i;
        }
        if (b < 0) break;
        attendre_physique(c, vm);
        int j = ici[b];
        const int neuve = j < 0;
        neuve ? neufs-- : revus--;
        if (neuve) {   // la place la plus vieille
            j = 0;
            for (int i = 1; i < NB && vues[j].cle.rec; i++)
                if (!vues[i].cle.rec || g_etape - vues[i].quand > g_etape - vues[j].quand) j = i;
            vues[j].cachee = 0;
        }
        V3 ou;
        uint64_t qui;
        const But but = but_de(k[b].p, k[b].rayon, TOUT_PRES, k[b].cle);
        const int cachee = !degage(c, vm, &g, axe->o, k[b].p, &but, &ou, &qui);
        static int dites;
        if (g_trace && dites < 500 && (neuve || cachee != vues[j].cachee))
            dites++, api->log("check sight: %llx part %d, %.0f away: %s, the ray ends %.0f from it, %.0f from the ship, on %.30s", (unsigned long long)k[b].cle.rec, k[b].cle.partie,
                              norme(moins(k[b].p, axe->o)), cachee ? "hidden" : "in view", norme(moins(ou, k[b].p)), norme(moins(ou, axe->o)), qui ? nom_de(qui) : "nothing known");
        vues[j] = (Vue){k[b].cle, g_etape, cachee}, ici[b] = j;
        g_vues.rayons++, g_vues.clairs += !cachee;
    }
    for (int i = 0; i < n; i++) k[i].cachee = ici[i] >= 0 && vues[ici[i]].cachee && norme(moins(k[i].p, axe->o)) >= 200;
    // Tout serait caché, depuis le début : les rayons touchent autre chose que des murs. On ne les croit plus, jusqu'au premier qui passe.
    const int sans = g_vues.rayons >= 150 && !g_vues.clairs;
    if (sans != g_vues.sans) api->log("line of sight: %s", sans ? "every target would be hidden, so it is left out" : "back in use");
    g_vues.sans = sans;
    for (int i = 0; i < n && sans; i++) k[i].cachee = 0;
}
// (essais) Les constantes de ce contrôleur d'armes qui désignent des ressources : celles d'un rayon en font partie
static void dire_constantes(uint64_t combat) {
    static uint64_t dits[4];
    const uint64_t k = combat ? lire64(combat + 0x30) : 0, type = combat ? lire64(combat) : 0;
    int i = 0;
    while (i < 4 && dits[i] && dits[i] != type) i++;
    if (!bonne(k) || !bonne(type) || i == 4 || dits[i] == type) return;
    dits[i] = type;
    Regard g;
    api->log("check rays: %.40s, usable %d", nom_type(type), regard_de(combat, &g));
    static const uint32_t ou[] = {0x2d0, 0x2e8, 0x300};
    for (int j = 0; j < 3; j++)
        if (lire_o(k + ou[j] + 0x10) == 0x11) dire_filtre(k + ou[j], ou[j]);
}

// ---------------------------------------------------------------------------------------------------------- la voie libre

// La boîte de cette forme dans le monde, telle que la physique la tient à jour : la seule taille connue d'un maillage. Toutes ses
// formes sont dans une table : la fiche du composant, l'objet de Bullet, et chez lui les deux coins. (Une forme éteinte n'y est pas.)
// La table n'est parcourue qu'une fois par étape : ses entrées, rangées par fiche.
#define TABLE_MAX 8192
static int boite_physique(uint64_t vm, uint64_t fiche, V3 *centre, V3 *demi) {
    const uint64_t app = lire64(vm + 0x30), p = bonne(app) ? lire64(app + 0x9f0) : 0, t = bonne(p) ? lire64(p + 0x488) : 0;
    const float echelle = bonne(p) ? lire_f(p + 0x190) : 0;
    if (!bonne(t) || !(echelle > 0.0001f && echelle < 100)) return 0;
    const int n = lire_i(t + 0x18);
    const uint64_t cles = lire64(t + 0x38), entrees = lire64(t + 0x48);
    int vus = 0;
    V3 bas = v3(0, 0, 0), haut = bas;
    if (n <= 0 || n > TABLE_MAX || !bonne(cles) || !bonne(entrees)) return 0;
    static struct { uint64_t cles, entrees; uint32_t quand; int n; } lue;
    static int16_t tete[2048], suivante[TABLE_MAX];   // des rangs dans `cles`, plus un ; une suivante est toujours plus petite : pas de boucle
    static int32_t entree[TABLE_MAX];
#define CASE_DE(f) ((uint32_t)((f) >> 3) * 2654435761u >> 21)
    if (lue.quand != g_etape || lue.n != n || lue.cles != cles || lue.entrees != entrees) {
        memset(tete, 0, sizeof tete);
        for (int i = 0; i < n; i++) {
            const int32_t j = lire_i(cles + 16u * (uint32_t)i + 8);
            if (j < 0 || j > 16384) continue;
            int16_t *const t1 = &tete[CASE_DE(lire64(entrees + 0x80ull * (uint32_t)j + 0x58))];
            entree[i] = j, suivante[i] = *t1, *t1 = (int16_t)(i + 1);
        }
        lue.cles = cles, lue.entrees = entrees, lue.quand = g_etape, lue.n = n;
    }
    for (int i = tete[CASE_DE(fiche)]; i; i = suivante[i - 1]) {
        const uint64_t e = entrees + 0x80ull * (uint32_t)entree[i - 1];
        if (lire64(e + 0x58) != fiche) continue;
        const uint64_t o = lire64(e + 0x18), h = bonne(o) && lire64(o + 0x120) == e ? lire64(o + 0xc8) : 0;
        if (!bonne(h) || lire64(h) != o) continue;
        const V3 x = fois(lire_v(h + 0x20), 1 / echelle), y = fois(lire_v(h + 0x30), 1 / echelle);
        if (!fini(x) || !fini(y)) continue;
        bas = vus ? v3(fminf(bas.x, x.x), fminf(bas.y, x.y), fminf(bas.z, x.z)) : x;
        haut = vus ? v3(fmaxf(haut.x, y.x), fmaxf(haut.y, y.y), fmaxf(haut.z, y.z)) : y;
        vus = 1;
    }
    *centre = fois(plus(bas, haut), 0.5f), *demi = fois(moins(haut, bas), 0.5f);
    return vus;
}
// Une forme de collision, telle qu'elle est à cette étape
static int bloc_de(SarCpu *c, uint64_t vm, uint64_t forme, Bloc *b) {
    const uint64_t fiche = lire64(forme + 8), k = lire64(forme + 0x30);
    const uint64_t entite = bonne(fiche) ? entite_de(fiche) : 0;
    V3 p, s, d = v3(0, 0, 0);
    b->rond = 0;
    if (!entite || !repere(c, vm, entite, &p, &b->q, &s)) return 0;
    if (bonne(k)) {
        const uint32_t nom = lire_u(lire64(forme) + 0x30), type = lire_o(k + 0x238);
        const float r = lire_f(k + 0x228);
        if ((nom == 0xbc0506e9 || nom == 0x0c5e57a3) && type == 6) d = lire_v(k + 0x228);
        else if (nom == 0x38ee9800 && type == 4) d = v3(r, r, r), b->rond = 1;
        else if (nom == 0x45ac1e41 && type == 4 && lire_o(k + 0x250) == 4) d = fois(v3(1, 1, 1), r / 2 + lire_f(k + 0x240));
    }
    if (d.x == 0 && d.y == 0 && d.z == 0) {   // un maillage ; grand, sa boîte ne dit rien de sa forme, mais les rayons le voient
        b->q = (Q4){0, 0, 0, 1};
        if (boite_physique(vm, fiche, &b->p, &b->demi)) return fmaxf(b->demi.x, fmaxf(b->demi.y, b->demi.z)) < 450;
        b->p = p, b->demi = v3(80, 80, 80);
        return 1;
    }
    const V3 l = lire_v(forme + 0xa0);
    b->demi = v3(borne(fabsf(d.x * s.x), 5, 2500), borne(fabsf(d.y * s.y), 5, 2500), borne(fabsf(d.z * s.z), 5, 2500));
    b->p = plus(p, q_tourner(b->q, v3(s.x * l.x, s.y * l.y, s.z * l.z)));
    return fini(b->p) && fini(b->demi) && fabsf(b->q.x * b->q.x + b->q.y * b->q.y + b->q.z * b->q.z + b->q.w * b->q.w - 1) < 0.1f;
}
#define BLOCS_MAX 96
typedef struct {
    Bloc b[BLOCS_MAX];
    uint64_t fiche[BLOCS_MAX];
    int n;
    V3 ou;           // les plus proches de cette ligne d'abord : d'où, vers où, jusqu'où, et à cette distance autour
    V3 vers;
    float portee, autour;
    float sur;       // jusqu'à cette distance d'elle, rien ne manque
} Blocs;
static float a_cote(const Blocs *r, V3 p) {
    const V3 e = moins(p, r->ou);
    return fmaxf(0, norme(moins(e, fois(r->vers, borne(scalaire(e, r->vers), r->autour, r->portee - r->autour)))) - r->autour);
}
// Par où il passerait, mené vers `u` : il lui faut d'abord tourner. Sur ses rails, qui tournent aussi, le nez ne s'en écarte pas
// de plus de 40 degrés, l'Arwing glisse de côté 1,4 fois plus vite que son angle ne le dit, et le jeu le retient au bord de son
// couloir, à 700 de côté (1100 par endroits), 612 de haut (680 par endroits) : là, il glisse le long. Le sous-marin aussi, mais
// de côté seulement. En zone ouverte, il vire.
enum { VIRAGE = 8 };
typedef struct { V3 p[VIRAGE + 1]; } Chemin;
static Chemin chemin(const Axe *axe, V3 u, float loin, float duree) {
    Chemin m = {.p = {axe->o}};
    const float dt = duree / VIRAGE, pas = loin / VIRAGE, vite = axe->vire * dt;
    if (axe->rails && axe->vire <= 0) {
        for (int j = 0; j < VIRAGE; j++) m.p[j + 1] = plus(m.p[j], fois(unitaire(u), pas));
        return m;
    }
    if (!axe->rails) {
        float l = lacet_de(axe->d), t = tangage_de(axe->d);
        for (int j = 0; j < VIRAGE; j++) {
            const float a = borne(replier(lacet_de(u) - l) * 0.9f, -vite, vite), b = borne((tangage_de(u) - t) * 0.9f, -vite, vite);
            m.p[j + 1] = plus(m.p[j], fois(vers(l + a / 2, t + b / 2), pas)), l += a, t += b;
        }
        return m;
    }
    float base = lacet_de(axe->rail), pente = tangage_de(axe->rail);
    float l = replier(lacet_de(axe->d) - base), t = tangage_de(axe->d) - pente, x = 0, y = 0;   // x : à gauche des rails, y : au-dessus
    const float l1 = borne(replier(lacet_de(u) - base), -39, 39), t1 = borne(tangage_de(u) - pente, -39, 39), k = axe->glisse ? 1.4f : 1;
    V3 centre = axe->o, gauche = vers(base + 90, 0), haut = vectoriel(axe->rail, gauche);
    const float bord = axe->large ? 1100 : 700, plafond = !axe->glisse ? 1e6f : axe->haute ? 680 : 612;
    int tenu = 0;
    if (axe->couloir && fini(axe->milieu)) {
        const V3 e = moins(axe->o, axe->milieu);
        const float x0 = scalaire(e, gauche), y0 = scalaire(e, haut);
        tenu = norme(e) < 2500 && fabsf(x0) <= bord + 20 && fabsf(y0) <= plafond + 20;   // déjà dehors : ce couloir n'est pas le sien
        if (tenu) x = x0, y = y0, centre = plus(axe->milieu, fois(axe->rail, scalaire(e, axe->rail)));
    }
    for (int j = 0; j < VIRAGE; j++) {
        const float a = borne((l1 - l) * 0.9f, -vite, vite), b = borne((t1 - t) * 0.9f, -vite, vite);
        const V3 d = vers(l + a / 2, t + b / 2);
        centre = plus(centre, fois(vers(base + axe->tourne * dt / 2, pente + axe->monte * dt / 2), pas * d.x));
        l += a, t += b, base += axe->tourne * dt, pente += axe->monte * dt, x += k * d.y * pas, y += k * d.z * pas;
        if (tenu) x = borne(x, -bord, bord), y = borne(y, -plafond, plafond);
        gauche = vers(base + 90, 0), haut = vectoriel(vers(base, pente), gauche);
        m.p[j + 1] = plus(centre, plus(fois(gauche, x), fois(haut, y)));
    }
    return m;
}
static V3 point_de(const Chemin *m, float part) {   // de 0 à 1
    const float x = borne(part, 0, 1) * VIRAGE;
    const int j = x >= VIRAGE ? VIRAGE - 1 : (int)x;
    return plus(m->p[j], fois(moins(m->p[j + 1], m->p[j]), x - (float)j));
}
// Les blocs assez près de la voie pour compter, la cible comprise : elle aussi, on peut la heurter. autour : 0, ou jusqu'où un virage peut le mener à côté
static void blocs_devant(SarCpu *c, uint64_t vm, V3 de, V3 d, float portee, float autour, Blocs *r) {
    enum { FORMES = 16 };
    typedef struct { uint64_t fiche, forme[FORMES]; int32_t gen, forme_gen[FORMES]; uint32_t cherche, lu, vu[FORMES]; int n, saute; V3 p[FORMES], v[FORMES]; Q4 q[FORMES]; float tour[FORMES]; } Connu;
    static Connu connus[1024];
    struct { float l; int i; } pres[BLOCS_MAX];   // les plus proches de la voie, dans l'ordre
    int cherches = 12, np = 0, restent = 300;     // de nouvelles formes à trouver, par étape ; des formes à regarder
    r->n = 0, r->sur = INFINITY, r->ou = de, r->vers = d, r->portee = portee, r->autour = autour;
    for (int i = 0; i < g_nobstacles; i++) {
        const float l = a_cote(r, g_obstacles[i].ici);
        if (l > 1500) continue;
        if (np == BLOCS_MAX) {   // plus de place : le plus loin s'en va, et on le sait
            r->sur = fminf(r->sur, fmaxf(l, pres[np - 1].l));
            if (l >= pres[np - 1].l) continue;
            np--;
        }
        int j = np++;
        for (; j > 0 && pres[j - 1].l > l; j--) pres[j] = pres[j - 1];
        pres[j].l = l, pres[j].i = i;
    }
    for (int i = 0; i < np; i++) {
        const Obstacle *o = &g_obstacles[pres[i].i];
        const uint64_t obj = objet_de(o->fiche, o->gen), ent = obj ? entite_de(o->fiche) : 0;
        if (!ent) continue;
        const uint32_t h = (uint32_t)(o->fiche >> 3) * 2654435761u >> 22;
        Connu *k = NULL;
        for (uint32_t j = 0; j < 16; j++) {   // la sienne, sinon celle qui n'a pas servi depuis le plus longtemps
            Connu *const x = &connus[(h + j) % 1024];
            if (x->fiche == o->fiche) { k = x; break; }
            if (!k || g_etape - x->lu > g_etape - k->lu) k = x;
        }
        if (k->fiche != o->fiche || k->gen != o->gen) *k = (Connu){.fiche = o->fiche, .gen = o->gen, .n = -1, .saute = nommee(lire64(obj), "as_jump")};
        k->lu = g_etape;
        if ((k->n < 0 || g_etape - k->cherche > 90) && cherches > 0) {   // ses formes changent parfois
            uint64_t f[FORMES];
            k->n = formes(ent, -1, f, FORMES), k->cherche = g_etape, cherches--;
            for (int j = 0; j < k->n; j++) {
                const uint64_t avant = k->forme[j];
                k->forme[j] = lire64(f[j] + 8), k->forme_gen[j] = bonne(k->forme[j]) ? lire_i(k->forme[j] + 0x40) : 0;
                if (avant != k->forme[j]) k->vu[j] = 0;
            }
        }
        if (k->n < 0 || r->n >= BLOCS_MAX) r->sur = fminf(r->sur, pres[i].l);   // pas encore cherché, ou plus de place : on ne sait pas
        for (int j = 0; j < k->n; j++) {
            if (r->n >= BLOCS_MAX || !restent) { r->sur = fminf(r->sur, pres[i].l); break; }
            restent--;
            const uint64_t f = objet_de(k->forme[j], k->forme_gen[j]);
            Bloc *b = &r->b[r->n];
            if (!f || !lire_o(f + 0x64) || !bloc_de(c, vm, f, b)) continue;
            // Chaque forme a son allure : des bras s'ouvrent, une tour bascule sur son pied.
            const uint32_t pas = g_etape - k->vu[j];
            if (pas > 0 && pas <= 6 && k->vu[j]) {
                const V3 v = fois(moins(b->p, k->p[j]), 1 / (ETAPE * (float)pas));
                const Q4 a = b->q, z = k->q[j];
                const float s = a.x * z.x + a.y * z.y + a.z * z.z + a.w * z.w < 0 ? -1 : 1, x = a.x - s * z.x, y = a.y - s * z.y, w = a.w - s * z.w, u = a.z - s * z.z;
                k->v[j] = norme(v) < 6000 ? plus(k->v[j], fois(moins(v, k->v[j]), 0.5f)) : v3(0, 0, 0);
                k->tour[j] += 0.25f * (2 * sqrtf(x * x + y * y + u * u + w * w) / (ETAPE * (float)pas) - k->tour[j]);
            } else if (pas) {
                k->v[j] = v3(0, 0, 0), k->tour[j] = 0;
            }
            k->p[j] = b->p, k->q[j] = b->q, k->vu[j] = g_etape, b->v = k->v[j];
            if (k->tour[j] > 0.15f) {   // elle tourne : d'ici une seconde, son grand côté peut être partout autour
                const float grand = fmaxf(b->demi.x, fmaxf(b->demi.y, b->demi.z)) * fminf(k->tour[j], 1);
                b->demi = v3(fmaxf(b->demi.x, grand), fmaxf(b->demi.y, grand), fmaxf(b->demi.z, grand));
            }
            if (k->saute) b->demi.z += 400;   // ce robot saute devant le vaisseau : passer à côté, ni au-dessus ni dessous
            r->fiche[r->n++] = o->fiche;
        }
    }
}
#define LIBRE 2.0f
#define PRES 4000.0f   // plus près de la cible que cela, un détour se compte depuis la direction du vol
// Quand rencontre-t-il un bloc sur ce chemin, de 0 à 1 ; LIBRE : pas avant `part`. Un gros compte jusqu'à `gros` : il faut plus de
// temps pour passer à côté. doute : de combien un bloc grossit en chemin, par unité dont il avance ; ce qui bouge change d'avis.
// *qui : la fiche de ce qui gêne, 0 : rien que l'on connaisse
static float temps_bloc(const Blocs *r, const Chemin *m, float duree, float part, float gros, float doute, uint64_t *qui) {
    const float t = duree / VIRAGE;
    float pres = LIBRE;
    for (int j = 1; j <= VIRAGE; j++)
        if (a_cote(r, m->p[j]) + 500 > r->sur) return *qui = 0, 0;   // quelque chose de trop près n'a pas pu être regardé
    V3 milieu[VIRAGE];
    float demi[VIRAGE];
    for (int j = 0; j < VIRAGE; j++) milieu[j] = fois(plus(m->p[j], m->p[j + 1]), 0.5f), demi[j] = norme(moins(m->p[j + 1], m->p[j])) / 2;
    for (int i = 0; i < r->n; i++) {
        Bloc b = r->b[i];
        const float flou = doute * norme(b.v) * t, taille = norme(b.demi) + 1.75f * LARGEUR + norme(b.v) * t + 1.8f * VIRAGE * flou, fin = fminf(pres, fmaxf(b.demi.x, fmaxf(b.demi.y, b.demi.z)) > 400 ? gros : part);
        for (int j = 0; j < VIRAGE && (float)j < fin * VIRAGE; j++, b.p = plus(b.p, fois(b.v, t)), b.demi = plus(b.demi, v3(flou, flou, flou))) {
            if (norme(moins(b.p, milieu[j])) > taille + demi[j]) continue;
            const float q = ((float)j + heurte(&b, m->p[j], m->p[j + 1], t)) / VIRAGE;
            if (q > (float)(j + 1) / VIRAGE) continue;
            if (q <= fin) pres = q, *qui = r->fiche[i];
            break;
        }
    }
    return pres;
}
// Ni mur devant une aile ou l'autre, le dessus, le ventre ? (Au ras du sol, le rayon du ventre part de dessous et ne rencontre rien.)
// La coque de l'Arwing contre un décor est une boule de 60, celle du sous-marin est moitié moins large. Des rayons droits, au
// milieu et tout autour, puis deux vis qui tournent autour du chemin en sens contraires : entre les rayons droits passe ce qui
// est mince, le bord d'une route ou une plate-forme.
#define VIS_PAS 130.0f
static float mur_entre(SarCpu *c, uint64_t vm, const Regard *g, V3 de, V3 a, const But *but, uint64_t *qui) {   // où, de 0 à 1 ; LIBRE : aucun
    const V3 l = moins(a, de), d = unitaire(l), cote = fois(unitaire(vectoriel(d, v3(0, 0, 1))), g->tour), haut = vectoriel(cote, d);
    const float loin = norme(l), k = 0.7071f;
    V3 bords[8] = {cote, haut, fois(cote, -1), fois(haut, -1), fois(plus(cote, haut), k), fois(moins(cote, haut), k), fois(moins(haut, cote), k), fois(plus(cote, haut), -k)}, milieu = v3(0, 0, g->sol), ou;
    for (int i = 0; i < 8 && g->sol > 0; i++) bords[i].z = fmaxf(bords[i].z, g->sol);
    attendre_physique(c, vm);
    for (int i = 0; i < 9; i++) {
        const V3 x = i ? bords[i - 1] : milieu;
        if (!degage(c, vm, g, plus(de, x), plus(a, x), but, &ou, qui)) return fini(ou) ? borne(norme(moins(ou, plus(de, x))) / fmaxf(loin, 1), 0, 1) : 0;
    }
    const int n = (int)borne(ceilf(loin / VIS_PAS), 2, 16), phase = (int)g_etape;   // d'une étape à l'autre, les vis passent ailleurs
    for (int i = 0; i < n; i++)
        for (int sens = 1; sens <= 3; sens += 2) {
            const V3 p = plus(plus(de, fois(l, (float)i / (float)n)), bords[(sens * i + phase) & 3]);
            if (!degage(c, vm, g, p, plus(plus(de, fois(l, (float)(i + 1) / (float)n)), bords[(sens * (i + 1) + phase) & 3]), but, &ou, qui))
                return fini(ou) ? borne(scalaire(moins(ou, de), d) / fmaxf(loin, 1), 0, 1) : 0;
        }
    return LIBRE;
}
static float temps_mur(SarCpu *c, uint64_t vm, const Regard *g, const Chemin *m, float part, const But *but, uint64_t *qui) {   // deux cordes suffisent à un virage
    const V3 k = point_de(m, part / 2);
    float t = mur_entre(c, vm, g, m->p[0], k, but, qui);
    if (t <= 1) return t * part / 2;
    t = mur_entre(c, vm, g, k, point_de(m, part), but, qui);
    return t <= 1 ? (1 + t) * part / 2 : LIBRE;
}
static V3 devier(V3 d, int detour) {   // vers la cible, ou à côté
    if (!detour) return unitaire(d);
    return vers(lacet_de(d) + kDetours[detour - 1][0], borne(tangage_de(d) + kDetours[detour - 1][1], -85, 85));
}
// Le détour du moment passe-t-il encore ?
static int garder(SarCpu *c, uint64_t vm, const Axe *axe, V3 d, float loin, float duree, float part, const Blocs *blocs, const Regard *g, const But *but, int detour) {
    uint64_t qui;
    const Chemin m = chemin(axe, devier(d, detour), loin, duree);
    return temps_bloc(blocs, &m, duree, part, part, 0, &qui) >= LIBRE && temps_mur(c, vm, g, &m, part, but, &qui) >= LIBRE;
}
// À chaque étape : peut-on mener le vaisseau vers sa cible ? Sinon, à côté de ce qui gêne ; sinon, le laisser au joueur. Une
// seconde de vol doit être libre, même si la cible est plus près : il ne s'arrête pas à elle. Sans rayons, il ne voit pas les
// murs : il ne mène rien. e : de près, passer à côté de la cible, et du côté qui est libre ; NULL : non.
static void chercher_voie(SarCpu *c, uint64_t vm, uint64_t combat, const Axe *axe, const Verrou *v, float vitesse, int detours, Ecart *e, Voie *r) {
    static Blocs blocs;
    static uint64_t suite;
    static Cle suivie;
    Regard g;
    const But but = {v->p, 0, {0}};   // la cible aussi a un corps
    const V3 d = moins(v->p, axe->o), avance = axe->rails && fini(axe->rail) ? axe->rail : axe->d;
    // Les détours partent de la direction de la cible ; de près, elle file de côté, et ils partent de celle du vol.
    const float reste = scalaire(d, avance);
    const V3 base = axe->rails || reste > 0 ? plus(d, fois(avance, fmaxf(0, PRES - reste))) : d;
    // Un détour doit être libre plus loin que ce qui donne l'alerte, et la voie aussi avant d'y revenir : sinon il change d'avis
    // sans cesse. Les chemins vont plus loin encore, pour prendre tout de suite le bon côté d'un gros obstacle.
    // Le sous-marin va lentement, mais il lui faut plus de temps pour se déplacer d'une longueur.
    const float devant = borne(vitesse * (axe->vire == VIRE_SOUSMARIN ? 2.2f : 1.1f), 300, 2200), loin = 2.2f * devant, duree = loin / fmaxf(vitesse, 100);
    // Sans cible, rien ne le presse d'y aller : il regarde plus loin.
    const int menee = v->cle.rec != 0;
    const float alerte = (menee ? 1 : 1.5f) / 2.2f, sur = menee ? 1.5f / 2.2f : 1, jusque = r->barre > 0 ? sur : alerte;
    // Ce qui bouge passe plus au large quand il choisit un côté, ou revient, que quand il vérifie : il ne change pas d'avis pour rien.
    const float doute = axe->vire == VIRE_SOUSMARIN ? 0.07f : 0.15f, revient = r->barre > 0 ? doute : 0;
    const Voie avant = *r;
    uint64_t qui = 0;
    if (!meme_cle(suivie, v->cle)) suivie = v->cle, suite = 0;   // les détours partent d'ailleurs
    if (norme(d) < 1) return;
    if (!regard_de(combat, &g) || g_vues.sans) {
        *r = (Voie){.barre = 15};
        return;
    }
    g.tour = axe->vire == VIRE_SOUSMARIN ? TOUR_SOUSMARIN : 75, g.sol = axe->vire <= 0 ? 5 : 0;   // le Landmaster roule : le sol n'est pas un mur
    V3 mene = e ? ecarter(e, axe->o, axe->d, v->p, v->rayon, vitesse) : v->p;
    const Chemin droit = chemin(axe, moins(mene, axe->o), loin, duree);
    attendre_physique(c, vm);   // avant boite_physique ; regarder ne l'a pas fait si aucun rayon n'était à tirer
    if (axe->rails) blocs_devant(c, vm, axe->o, unitaire(moins(droit.p[VIRAGE], axe->o)), loin, 0, &blocs);
    else blocs_devant(c, vm, axe->o, axe->d, loin, loin / 2, &blocs);
    if (axe->vire == VIRE_SOUSMARIN)
        for (int i = 0; i < blocs.n; i++) blocs.b[i].demi = moins(blocs.b[i].demi, v3(MINCE, MINCE, MINCE));   // plus mince que LARGEUR
    int libre = !v->cachee && temps_bloc(&blocs, &droit, duree, jusque, sur, revient, &qui) >= LIBRE && temps_mur(c, vm, &g, &droit, norme(d) < sur * loin ? sur : jusque, &but, &qui) >= LIBRE;
    if (libre && axe->rails && axe->vire > 0 && norme(d) < 1500) {   // de près, il le mène de moins en moins : lâché aussi, il doit passer
        const Chemin seul = chemin(axe, axe->rail, loin, duree);
        libre = temps_bloc(&blocs, &seul, duree, sur, sur, revient, &qui) >= LIBRE && temps_mur(c, vm, &g, &seul, sur, &but, &qui) >= LIBRE;
    }
    const uint64_t gene = qui;
    if (!libre && !v->cachee && e && e->choisi && !(axe->rails && norme(d) < 1500)) {   // à côté de la cible, la place est prise : un autre côté d'elle, s'il en a encore le temps
        const V3 ecart = moins(mene, v->p), tour = vectoriel(unitaire(d), ecart), cotes[3] = {tour, fois(tour, -1), fois(ecart, -1)};
        for (int i = 0; i < 3 && !libre; i++) {
            const V3 m = plus(v->p, cotes[i]);
            const Chemin a = chemin(axe, moins(m, axe->o), loin, duree);
            if (temps_bloc(&blocs, &a, duree, sur, sur, doute, &qui) >= LIBRE && temps_mur(c, vm, &g, &a, sur, &but, &qui) >= LIBRE) libre = 1, mene = m, e->cote = unitaire(cotes[i]);
        }
    }
    r->ecart = moins(mene, v->p);
    r->barre = !libre ? 15 : r->barre > 0 ? r->barre - 1 : 0;   // la voie libérée, il attend encore un peu
    if (!r->barre || !detours) {
        r->detour = 0;
    } else if (r->detour && garder(c, vm, axe, base, loin, duree, sur, &blocs, &g, &but, r->detour)) {
        // il y est, et il passe : ne pas changer d'avis
    } else if (libre) {
        r->barre = r->detour = 0;   // la voie de la cible est libre, et pas ce détour
    } else {
        int essais = 4, choix = 0;   // des rayons pour quatre détours par étape
        float cout[DETOURS], tard[DETOURS];
        Chemin ou[DETOURS];
        for (int i = 0; i < DETOURS; i++) {   // le plus petit écart d'abord, plutôt du côté où il va déjà ; celui du moment, s'il va encore
            const V3 u = devier(base, i + 1);
            ou[i] = chemin(axe, u, loin, duree);
            tard[i] = temps_bloc(&blocs, &ou[i], duree, 1, 1, doute, &qui);
            cout[i] = i + 1 == r->detour ? -1 : hypotf(kDetours[i][0], kDetours[i][1]) + 0.3f * ecart_angle(u, axe->d);
            if (tard[i] < LIBRE) cout[i] += 40 * (1 - tard[i]);
            if (suite >> i & 1 || tard[i] < sur) cout[i] = 1e9f;   // `suite` : les étapes d'avant viennent de les écarter
        }
        while (!choix && essais-- > 0) {
            int b = -1;
            for (int i = 0; i < DETOURS; i++)
                if (cout[i] < 1e8f && (b < 0 || cout[i] < cout[b])) b = i;
            if (b < 0) break;
            if (temps_mur(c, vm, &g, &ou[b], sur, &but, &qui) >= LIBRE) choix = b + 1;
            else suite |= 1ull << b, cout[b] = 1e9f;
        }
        if (!choix && blocs.n) {   // plus rien de libre assez loin : lâcher, sauf s'il va dans un bloc et qu'un détour l'évite plus longtemps
            const Chemin seul = chemin(axe, axe->rails ? axe->rail : axe->d, loin, duree);
            const float lache = fminf(temps_bloc(&blocs, &seul, duree, sur, sur, doute, &qui), temps_mur(c, vm, &g, &seul, sur, &but, &qui));
            int b = -1;
            for (int i = 0; i < DETOURS && lache < sur; i++)
                if (!(suite >> i & 1) && (b < 0 || tard[i] + (i + 1 == avant.detour ? 0.05f : 0) > tard[b] + (b + 1 == avant.detour ? 0.05f : 0))) b = i;
            const float seuil = lache + (avant.detour ? 0 : 0.08f);   // en plein détour, ne pas le lâcher et le reprendre
            if (b >= 0 && tard[b] > seuil) {
                if (fminf(tard[b], temps_mur(c, vm, &g, &ou[b], fminf(tard[b], sur), &but, &qui)) > seuil) choix = b + 1;
                else suite |= 1ull << b;
            }
        }
        r->detour = choix;
    }
    if (r->detour) r->sens = devier(base, r->detour);
    if (g_etape % 20 == 0 || r->detour || !r->barre) suite = 0;
    static int dites;
    if (g_trace && dites < 800 && (!avant.barre != !r->barre || avant.detour != r->detour)) {
        dites++;
        const char *const quoi = gene ? nom_de(gene) : v->cachee ? "what hides the target" : libre ? "nothing any more" : "a wall";
        if (!r->barre) api->log("check path: clear again");
        else if (r->detour) api->log("check path: %.30s is in the way, goes past it (%.0f, %.0f), %d objects near", quoi, kDetours[r->detour - 1][0], kDetours[r->detour - 1][1], blocs.n);
        else api->log("check path: %.30s is in the way, the ship is left to the player, %d objects near", quoi, blocs.n);
    }
}
// (essais) Le bouclier vient de baisser : ce qui est tout près, les objets et le décor
static void dire_choc(SarCpu *c, uint64_t vm, uint64_t combat, V3 p, float avant, float apres) {
    static int dits;
    Regard g;
    char t[700];
    int n = 0;
    if (dits++ >= 60) return;
    for (int i = 0; i < g_nobstacles && n < 420; i++) {
        const uint64_t o = objet_de(g_obstacles[i].fiche, g_obstacles[i].gen);
        const V3 d = moins(g_obstacles[i].ici, p);
        if (o && norme(d) < 500) n += snprintf(t + n, sizeof t - (size_t)n, "; %.30s kind %d (%.0f, %.0f, %.0f)", nom_type(lire64(o)), lire_i(o + 0x364), d.x, d.y, d.z);
    }
    if (regard_de(combat, &g)) {
        const But rien = {p, 0, {0}};
        Valeur v;
        moteur(c, F_PHYSIQUE, vm, NULL, &v);   // hors de l'étape du réticule : attendre_physique croirait l'avoir déjà fait
        for (int i = 0; i < 26 && n < 600; i++) {
            const int k = i < 13 ? i : i + 1;   // toutes les directions d'un cube, sauf aucune
            const V3 u = unitaire(v3((float)(k / 9 - 1), (float)(k / 3 % 3 - 1), (float)(k % 3 - 1)));
            V3 ou;
            uint64_t qui;
            if (!degage(c, vm, &g, p, plus(p, fois(u, 160)), &rien, &ou, &qui)) n += snprintf(t + n, sizeof t - (size_t)n, "; ground %.0f toward (%.0f, %.0f, %.0f)", norme(moins(ou, p)), u.x * 10, u.y * 10, u.z * 10);
        }
    }
    t[n] = 0;
    api->log("check hit: shield %.0f -> %.0f at (%.0f, %.0f, %.0f)%s", avant, apres, p.x, p.y, p.z, n ? t : ", nothing near");
}
// Est-il toujours là, et en vie ?
static int en_vie(Cle k) {
    const uint64_t o = objet_de(k.rec, k.gen);
    return o && lire_i(o + 0x3c) == 2;
}
#endif
