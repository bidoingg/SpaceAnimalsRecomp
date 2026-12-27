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
static int placer(SarCpu *c, uint64_t vm, uint64_t entite, V3 local, V3 *p, float *taille) {
    const Valeur e = valeur_entite(entite);
    Valeur r;
    Q4 q;
    V3 s;
    if (!position(c, vm, entite, p)) return 0;
    moteur(c, F_ROTATION, vm, &e, &r);
    if (r.o[16] != 7) return 0;
    memcpy(&q, r.o, sizeof q);
    moteur(c, F_ECHELLE, vm, &e, &r);
    memcpy(&s, r.o, sizeof s);
    static int dit;
    if (g_trace && !dit++) api->log("check scale: tag %d, (%.3f, %.3f, %.3f)", r.o[16], s.x, s.y, s.z);
    const float a[3] = {fabsf(s.x), fabsf(s.y), fabsf(s.z)};
    for (int i = 0; i < 3; i++)
        if (!(a[i] > 0.01f && a[i] < 100)) s = v3(1, 1, 1);   // pas une échelle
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
static uint64_t forme_dessous(uint64_t entite, int numero) {
    const uint64_t e = lire64(g_main + 0xf0ac058);
    if (!bonne(e)) return 0;
    const uint64_t entites = lire64(e + 0xd0), composants = lire64(e + 0xd8), h = lire64(e + 0xe8);
    const uint64_t liens = bonne(h) ? lire64(h + 0x38) : 0;
    if (!bonne(entites) || !bonne(composants) || !bonne(liens) || entite < entites || (entite - entites) % 0xb8) return 0;
    const uint64_t rang = (entite - entites) / 0xb8;
    if (rang >= 0xffff) return 0;
    uint16_t file[160];
    int n = 0;
    file[n++] = (uint16_t)rang;
    for (int i = 0; i < n; i++) {
        const uint64_t x = entites + 0xb8ull * file[i], l = lire64(x + 0x70);
        const int m = lire_i(x + 0x78);
        for (int j = 0; bonne(l & ~7ull) && j < m && j < 64; j++) {
            const uint64_t f = composants + 0x58ull * lire_u16(l + 2u * (uint32_t)j), o = objet_de(f, lire_i(f + 0x40));
            if (!o) continue;
            if (numero_forme(o, lire_u(lire64(o) + 0x30)) == numero && lire_o(o + 0x64)) return o;
        }
        uint32_t s = lire_u16(liens + 16ull * file[i] + 0xc);
        for (int garde = 0; s != 0xffff && n < (int)(sizeof file / sizeof *file) && garde < 128; garde++) {
            file[n++] = (uint16_t)s;
            s = lire_u16(liens + 16ull * s + 0xa);
        }
    }
    return 0;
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

// Tous les ennemis que l'on peut viser depuis `axe`, et leurs parties. garde : la cible du moment, relevée où qu'elle soit.
static int recenser(SarCpu *c, uint64_t vm, const Axe *axe, const Verrou *garde, int par_parties, Candidat *sortie) {
    Releve r = {sortie, 0, garde};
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
        k.grand = boss;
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
// de vehicle_combat_controller. Rien de touché, ou à moins de 480 unités de la cible : elle est en vue.
#define TOUT_PRES 480.0f
static int g_regarde;                    // les fonctions qu'il faut sont là
static struct { int neuves, bouchees; } g_vues;   // depuis que ce vaisseau vole : premières fois, et celles où quelque chose cachait la cible
typedef struct { Valeur masque, groupe; } Regard;
static int regard_de(uint64_t combat, Regard *g) {
    const uint64_t k = combat ? lire64(combat + 0x30) : 0;
    if (!bonne(k) || lire_o(k + 0x2f8) != 0x11 || lire_o(k + 0x310) != 0x11 || !lire64(k + 0x2e8) || !lire64(k + 0x300)) return 0;
    memcpy(&g->masque, sar_guest_ptr(k + 0x2e8), sizeof g->masque), memcpy(&g->groupe, sar_guest_ptr(k + 0x300), sizeof g->groupe);
    return 1;
}
static int en_vue(SarCpu *c, uint64_t vm, const Regard *g, V3 de, V3 a, float marge, V3 *ou) {
    static const uint32_t non;
    const Valeur args[7] = {valeur(6, &de, sizeof de), valeur(6, &a, sizeof a), g->masque, g->groupe, valeur(3, &non, 4), valeur(3, &non, 4), valeur(3, &non, 4)};
    Valeur touche, p;
    moteur(c, F_RAYON, vm, args, &touche);
    *ou = a;
    if (touche.o[16] != 0x11 || !lire64((uint64_t)(uintptr_t)touche.o)) return 1;
    moteur(c, F_RAYON_OU, vm, &touche, &p);
    if (p.o[16] != 6) return 1;
    memcpy(ou, p.o, sizeof *ou);
    return !fini(*ou) || norme(moins(*ou, a)) <= marge;
}
// Sur le chemin de la cible, une aile de chaque côté et le dessus : un pilier, une arche, une paroi ? Pas le dessous : le
// vaisseau suit aussi une cible au ras du sol.
static int chemin_barre(SarCpu *c, uint64_t vm, uint64_t combat, V3 de, const Verrou *v, float devant) {
    Regard g;
    const V3 d = moins(v->p, de);
    const float l = norme(d);
    if (!g_regarde || g_vues.neuves < 0 || !(l > 1) || !regard_de(combat, &g)) return 0;
    const V3 cote = unitaire(vectoriel(d, v3(0, 0, 1))), haut = vectoriel(cote, unitaire(d));
    const V3 a = l <= devant ? v->p : plus(de, fois(d, devant / l)), decale[3] = {fois(cote, 90), fois(cote, -90), fois(haut, 50)};
    Valeur rien;
    moteur(c, F_PHYSIQUE, vm, NULL, &rien);
    V3 ou;
    for (int i = 0; i < 3; i++)
        if (!en_vue(c, vm, &g, plus(de, decale[i]), plus(a, decale[i]), l <= devant ? fmaxf(2 * v->rayon, TOUT_PRES) : 0, &ou)) return 1;
    return 0;
}
// Pour chaque candidat : quelque chose le cache-t-il ? La cible du moment à chaque étape, les autres à tour de rôle.
static void regarder(SarCpu *c, uint64_t vm, uint64_t combat, const Axe *axe, const Verrou *v, Candidat *k, int n) {
    typedef struct { Cle cle; uint32_t quand; int cachee; } Vue;
    static Vue vues[96];
    static uint32_t etape;
    enum { NB = sizeof vues / sizeof *vues };
    Regard g;
    int ici[CIBLES_MAX], neufs = 24, revus = 4, attendu = 0;   // par étape : jamais vus, déjà vus
    if (!g_regarde || g_vues.neuves < 0 || !n || !regard_de(combat, &g)) return;
    etape++;
    for (int i = 0; i < n; i++) {
        ici[i] = -1;
        for (int j = 0; j < NB && !k[i].grand; j++)
            if (vues[j].quand && etape - vues[j].quand < 60 && meme_cle(vues[j].cle, k[i].cle)) ici[i] = j;
    }
    for (;;) {
        int b = -1;
        float s = 0;
        for (int i = 0; i < n; i++) {
            const V3 d = moins(k[i].p, axe->o);
            const float l = norme(d), angle = ecart_angle(d, axe->d);
            if (k[i].grand || l > axe->portee || l < 200 || angle > (axe->rails ? 50 : 75)) continue;
            const uint32_t vieux = ici[i] < 0 ? 0 : etape - vues[ici[i]].quand;
            const float presse = ici[i] < 0 ? (neufs > 0 ? 500 - angle : 0) : !vieux ? 0 : v->actif && meme_cle(k[i].cle, v->cle) ? 1000 : vieux >= 6 && revus > 0 ? (float)vieux : 0;
            if (presse > s) s = presse, b = i;
        }
        if (b < 0) break;
        if (!attendu++) {   // comme les scripts du jeu : la physique de cette étape doit avoir fini
            Valeur rien;
            moteur(c, F_PHYSIQUE, vm, NULL, &rien);
        }
        int j = ici[b];
        const int neuve = j < 0;
        neuve ? neufs-- : revus--;
        if (neuve) {   // la place la plus vieille
            j = 0;
            for (int i = 1; i < NB; i++)
                if (!vues[i].quand || (vues[j].quand && etape - vues[i].quand > etape - vues[j].quand)) j = i;
            vues[j].cachee = 0;
        }
        V3 ou;
        const int cachee = !en_vue(c, vm, &g, axe->o, k[b].p, fmaxf(2 * k[b].rayon, TOUT_PRES), &ou);
        static int dites;
        if (g_trace && dites < 400 && (neuve || cachee != vues[j].cachee))
            dites++, api->log("check sight: %llx part %d, %.0f away: %s, the ray ends %.0f from it", (unsigned long long)k[b].cle.rec, k[b].cle.partie,
                              norme(moins(k[b].p, axe->o)), cachee ? "hidden" : "in view", norme(moins(ou, k[b].p)));
        vues[j] = (Vue){k[b].cle, etape, cachee}, ici[b] = j;
        g_vues.neuves += neuve, g_vues.bouchees += neuve && cachee;
    }
    for (int i = 0; i < n; i++) k[i].cachee = ici[i] >= 0 && vues[ici[i]].cachee;
    if (g_vues.neuves >= 40 && g_vues.bouchees == g_vues.neuves) {   // tout serait caché : les rayons touchent autre chose que des murs
        g_vues.neuves = -1;
        for (int i = 0; i < n; i++) k[i].cachee = 0;
        api->log("line of sight: every target would be hidden, so it is left out");
    }
}
// Est-il toujours là, et en vie ?
static int en_vie(Cle k) {
    const uint64_t o = objet_de(k.rec, k.gen);
    return o && lire_i(o + 0x3c) == 2;
}
#endif
