// tableau.h : les instruments du cockpit, dessinés. Rien du jeu ici : une structure de valeurs, les coins de chaque écran dans
// l'image, et des formes simples. essais/essai_tableau.c le dessine sans le jeu.
//
// Un écran du tableau de bord est vu de biais : ses instruments sont donnés dans son plan (x de 0 à sa largeur, y de 0 en haut à
// 1 en bas) et passent par la perspective de ses quatre coins. Le texte aussi : ses lettres sont des traits.
#ifndef TABLEAU_H
#define TABLEAU_H

// ---------------------------------------------------------------------------------------------------------------- les valeurs

enum { E_ENNEMI, E_CIBLE, E_BOSS, E_AMI, E_OBJET, E_TIR };   // un écho du radar
#define ECHOS_MAX 48
#define FILS_MAX 14         // boîtes dessinées d'une cible
typedef struct { float x, y, h; uint8_t genre; } Echo;       // de -1 à 1 : à droite, devant, au-dessus
typedef struct { V3 coin[8]; int visee; } Fil;               // vue du vaisseau : x à droite, y vers le haut, z devant ; de -1 à 1
typedef struct {
    int genre, libre;                    // ARWING… ; zone ouverte
    float bouclier;                      // 0 à 1
    int laser;                           // 0 simple, 1 double, 2 hyper
    int aile[2];                         // gauche, droite : 0 intacte, 1 abîmée, 2 arrachée
    int bombes, anneaux, abattus;        // bombes -1 : ce véhicule n'en a pas
    float charge, energie;               // du laser ; de la propulsion : 1 pleine
    int pousse, freine, surchauffe;
    float touche;                        // 1 à l'instant d'un choc, puis 0
    struct { int la; float vie; } equipier[3];   // Falco, Slippy, Peppy
    int nechos;
    float portee;                        // du radar, unités du jeu
    Echo echo[ECHOS_MAX];
    int verrou, cherche, seul, atteint, ferme, bombe, cachee, partie;   // la cible
    float dist, approche, vie, a_portee;       // approche : unités par seconde, positive si elle vient ; vie : 0 à 1, -1 inconnue ; a_portee : dist / portée des lasers
    char quoi[16];
    float age;                           // secondes depuis que cette cible est prise
    int nfils;
    Fil fil[FILS_MAX];
    int ralenti;                         // 0 : l'option est coupée ; 1 : prête ; 2 : en cours
    float reserve;
    float t;                             // secondes, pour ce qui clignote
} Instruments;

// -------------------------------------------------------------------------------------------------------------------- le plan

typedef struct {
    const SarHudCanvas *c;
    float m[8];       // la perspective : de (x / l, y) aux pixels
    float l;          // largeur, pour une hauteur de 1
    float px;         // pixels par unité, au milieu de ce que l'on voit
    float alpha;
    float bas;        // jusqu'où l'image montre ce plan, de 0 à 1
    float g, d;       // et entre quels x, au niveau de ses instruments
} Plan;

static void plan_point(const Plan *p, float x, float y, float *s) {
    const float u = x / p->l, w = p->m[6] * u + p->m[7] * y + 1;
    s[0] = (p->m[0] * u + p->m[1] * y + p->m[2]) / w;
    s[1] = (p->m[3] * u + p->m[4] * y + p->m[5]) / w;
}
// q : ses coins en pixels, haut gauche, haut droit, bas droit, bas gauche. l : sa largeur pour une hauteur de 1. Rend 0 s'il ne
// se dessine pas (écrasé, retourné, hors de l'image).
static int plan_poser(Plan *p, const SarHudCanvas *c, const float q[8], float l, float alpha) {
    const float dx1 = q[2] - q[4], dy1 = q[3] - q[5], dx2 = q[6] - q[4], dy2 = q[7] - q[5];
    const float sx = q[0] - q[2] + q[4] - q[6], sy = q[1] - q[3] + q[5] - q[7], d = dx1 * dy2 - dx2 * dy1;
    for (int i = 0; i < 8; i++)
        if (!isfinite(q[i]) || fabsf(q[i]) > 1e5f) return 0;
    if (!(fabsf(d) > 1) || !(l > 0.01f)) return 0;
    const float g = (sx * dy2 - dx2 * sy) / d, h = (dx1 * sy - sx * dy1) / d;
    if (g < -0.95f || h < -0.95f || g + h < -0.95f || g > 20 || h > 20) return 0;
    *p = (Plan){.c = c, .m = {q[2] - q[0] + g * q[2], q[6] - q[0] + h * q[6], q[0], q[3] - q[1] + g * q[3], q[7] - q[1] + h * q[7], q[1], g, h}, .l = l, .alpha = alpha};
    // ce que l'image en montre : le bas des écrans de côté est sous son bord
    float a[2], b[2];
    for (p->bas = 1; p->bas > 0.02f; p->bas -= 0.02f) {
        plan_point(p, 0, p->bas, a), plan_point(p, l, p->bas, b);
        if (fmaxf(a[1], b[1]) < c->height) break;
    }
    for (p->g = 0; p->g < l / 2; p->g += 0.02f * l) {   // sur une image moins large, leur bord aussi est dehors
        plan_point(p, p->g, p->bas * 0.88f, a);
        if (a[0] > 0) break;
    }
    for (p->d = l; p->d > l / 2; p->d -= 0.02f * l) {
        plan_point(p, p->d, p->bas * 0.88f, a);
        if (a[0] < c->width) break;
    }
    plan_point(p, 0, p->bas * 0.5f, a), plan_point(p, l, p->bas * 0.5f, b);
    p->px = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])) / l;
    return p->px > 20 && fminf(a[0], b[0]) < c->width && fmaxf(a[0], b[0]) > 0 && p->bas > 0.2f;
}
static uint32_t plan_ton(const Plan *p, uint32_t ton, float a) { return couleur(ton, a * p->alpha); }

// xy : n points ; ep : épaisseur, dans l'unité du plan ; jamais moins qu'un pixel
static void plan_ligne(const Plan *p, const float *xy, int n, int ferme, float ep, uint32_t col) {
    float s[2 * 40];
    if (n < 2 || n > 40 || !(col >> 24)) return;
    for (int i = 0; i < n; i++) plan_point(p, xy[2 * i], xy[2 * i + 1], s + 2 * i);
    p->c->polyline(p->c, s, n, ferme, fmaxf(ep * p->px, 1), col);
}
static void plan_trait(const Plan *p, float x0, float y0, float x1, float y1, float ep, uint32_t col) {
    const float xy[4] = {x0, y0, x1, y1};
    plan_ligne(p, xy, 2, 0, ep, col);
}
static void plan_plein(const Plan *p, const float *xy, int n, uint32_t col) {   // convexe
    float s[2 * 40];
    if (n < 3 || n > 40 || !(col >> 24)) return;
    for (int i = 0; i < n; i++) plan_point(p, xy[2 * i], xy[2 * i + 1], s + 2 * i);
    p->c->fill(p->c, s, n, col);
}
static void plan_boite(const Plan *p, float x0, float y0, float x1, float y1, uint32_t col) {
    const float xy[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
    if (x1 > x0) plan_plein(p, xy, 4, col);
}
static void plan_cadre(const Plan *p, float x0, float y0, float x1, float y1, float ep, uint32_t col) {
    const float xy[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
    plan_ligne(p, xy, 4, 1, ep, col);
}
// Un arc, de a0 à a1 (radians, y vers le bas) ; ep 0 : un disque
static void plan_arc(const Plan *p, float x, float y, float r, float a0, float a1, float ep, uint32_t col) {
    enum { N = 32 };
    float xy[2 * (N + 1)];
    const float part = fabsf(a1 - a0) / 6.2831853f;
    const int tour = part > 0.999f, n = ep > 0 ? (int)borne(ceilf(N * part), 2, N) : r * p->px < 7 ? 8 : N / 2;
    for (int i = 0; i <= n; i++) {
        const float a = a0 + (a1 - a0) * (float)i / (float)n;
        xy[2 * i] = x + r * cosf(a), xy[2 * i + 1] = y + r * sinf(a);
    }
    if (ep > 0) plan_ligne(p, xy, tour ? n : n + 1, tour, ep, col);
    else plan_plein(p, xy, n, col);
}
#define TOUR 6.2831853f
// La part d'un cercle, de son haut vers ses deux côtés, qui reste dans un autre cercle (X, Y, R)
static void plan_arc_dans(const Plan *p, float x, float y, float r, float X, float Y, float R, float ep, uint32_t col) {
    enum { N = 18 };
    float xy[2 * (2 * N + 1)];
    int n = 0;
    while (n <= N) {
        const float a = TOUR / 2 * (float)n / N, dx = x - X + r * sinf(a), dy = y - Y - r * cosf(a);
        if (dx * dx + dy * dy > R * R) break;
        n++;
    }
    for (int i = 1 - n; i < n; i++) {
        const float a = TOUR / 2 * (float)i / N;
        xy[2 * (i + n - 1)] = x + r * sinf(a), xy[2 * (i + n - 1) + 1] = y - r * cosf(a);
    }
    if (n > 1) plan_ligne(p, xy, 2 * n - 1, 0, ep, col);
}
static void plan_rond(const Plan *p, float x, float y, float r, float ep, uint32_t col) { plan_arc(p, x, y, r, 0, TOUR, ep, col); }

// Les lettres : des traits sur une grille de 5 points sur 7 (x de 0 à 4, y de 0 à 6) ; « , » lève le crayon
static const char *glyphe(char c) {
    static const char *const lettres[26] = {
        "06 02 20 42 46,04 44", "06 00 30 41 42 33 03,33 44 45 36 06", "41 30 10 01 05 16 36 45", "00 30 41 45 36 06 00", "40 00 06 46,03 33",
        "40 00 06,03 33", "41 30 10 01 05 16 36 45 43 23", "00 06,40 46,03 43", "10 30,20 26,16 36", "40 45 36 16 05", "00 06,40 03 46", "00 06 46",
        "06 00 23 40 46", "06 00 46 40", "10 30 41 45 36 16 05 01 10", "06 00 30 41 42 33 03", "10 30 41 45 36 16 05 01 10,24 46",
        "06 00 30 41 42 33 03,23 46", "41 30 10 01 02 13 33 44 45 36 16 05", "00 40,20 26", "00 05 16 36 45 40", "00 26 40", "00 16 23 36 40",
        "00 46,06 40", "00 23 40,23 26", "00 40 06 46"};
    static const char *const chiffres[10] = {
        "10 30 41 45 36 16 05 01 10", "11 20 26,16 36", "01 10 30 41 42 06 46", "01 10 30 41 42 33 44 45 36 16 05", "36 30 04 44",
        "40 00 03 33 44 45 36 16 05", "41 30 10 01 05 16 36 45 44 33 03", "00 40 16", "10 30 41 42 33 13 02 01 10,13 04 05 16 36 45 44 33",
        "05 16 36 45 41 30 10 01 02 13 43"};
    if (c >= 'A' && c <= 'Z') return lettres[c - 'A'];
    if (c >= '0' && c <= '9') return chiffres[c - '0'];
    return c == '-' ? "13 33" : c == '.' ? "25 26" : c == '%' ? "06 40,01 11,35 45" : c == '+' ? "21 25,03 43" : c == '/' ? "06 40" : "";
}
static float plan_largeur(const char *s, float h) { return s[0] ? ((float)strlen(s) * 5.6f - 1.6f) * h / 6 : 0; }
// (x, y) : le coin haut gauche, le milieu (sens 0) ou le coin haut droit (sens 1) du texte ; h : sa hauteur
static void plan_texte(const Plan *p, float x, float y, float h, int sens, uint32_t col, const char *s) {
    const float u = h / 6;
    x -= sens < 0 ? 0 : plan_largeur(s, h) * (sens ? 1 : 0.5f);
    for (; *s; s++, x += 5.6f * u) {
        float xy[2 * 24];
        int n = 0, un = -1;
        for (const char *g = glyphe(*s);; g++) {
            if (*g >= '0' && *g <= '9') {
                if (un < 0) un = *g - '0';
                else if (n < 24) xy[2 * n] = x + (float)un * u, xy[2 * n + 1] = y + (float)(*g - '0') * u, n++, un = -1;
            } else if (*g != ' ') {   // fin du trait
                if (n > 1) plan_ligne(p, xy, n, 0, 0.95f * u, col);
                n = 0;
                if (!*g) break;
            }
        }
    }
}
static void plan_nombre(const Plan *p, float x, float y, float h, int sens, uint32_t col, int n) {
    char s[16];
    snprintf(s, sizeof s, "%d", n);
    plan_texte(p, x, y, h, sens, col, s);
}

// ------------------------------------------------------------------------------------------------------------------ les tons

enum {   // 0xBBGGRR
    T_VERT = 0x7CFF4A, T_PALE = 0xD0FFC0, T_JAUNE = 0x3CE6FF, T_ORANGE = 0x2A8CFF, T_ROUGE = 0x3C46FF, T_BLEU = 0xFFC060, T_OR = 0x40C8FF, T_GRIS = 0xB4C0B4, T_FOND = 0x0C1206
};
static uint32_t ton_niveau(float k) { return k > 0.5f ? T_VERT : k > 0.25f ? T_JAUNE : T_ROUGE; }
static float battement(float t, float hz) { return 0.5f + 0.5f * cosf(t * hz * TOUR); }

// Le verre : il couvre l'animation que le jeu y montre
static void plan_verre(const Plan *p, float t) {
    const float bas = p->bas < 1 ? p->bas + 0.02f : 1;
    plan_boite(p, 0, 0, p->l, bas, plan_ton(p, T_FOND, 0.96f));
    for (int i = 0; i < 4; i++) {   // plus clair vers le haut
        const float k = (float)i / 4 * bas;
        plan_boite(p, 0, k, p->l, k + bas / 4, plan_ton(p, T_VERT, 0.045f - 0.01f * (float)i));
    }
    const float y = fmodf(t * 0.22f, 1.25f) * bas;   // le balayage de l'écran
    if (y < bas - 0.05f) plan_boite(p, 0, y, p->l, y + 0.05f, plan_ton(p, T_VERT, 0.035f));
}

// ------------------------------------------------------------------------------------------------------------- l'écran gauche

// Le vaisseau vu de dessus. (x, y) : son milieu ; k : la demi-envergure
static void silhouette(const Plan *p, const Instruments *i, float x, float y, float k) {
    static const float corps[] = {0, -1.05f, 0.13f, -0.30f, 0.20f, 0.30f, 0.12f, 0.62f, -0.12f, 0.62f, -0.20f, 0.30f, -0.13f, -0.30f};
    static const float aile[] = {0.20f, -0.10f, 0.46f, 0.02f, 1.0f, 0.62f, 0.98f, 0.74f, 0.42f, 0.44f, 0.20f, 0.34f};
    static const float moignon[] = {0.20f, -0.10f, 0.42f, 0.00f, 0.36f, 0.16f, 0.44f, 0.26f, 0.32f, 0.38f, 0.20f, 0.34f};
    float xy[16];
    const float choc = i->touche > 0 ? i->touche : 0;
    for (int n = 0; n < 7; n++) xy[2 * n] = x + corps[2 * n] * k, xy[2 * n + 1] = y + corps[2 * n + 1] * k;
    const uint32_t c = melange(ton_niveau(i->bouclier), T_ROUGE, choc);
    plan_plein(p, xy, 7, plan_ton(p, c, 0.20f + 0.3f * choc));
    plan_ligne(p, xy, 7, 1, 0.011f, plan_ton(p, c, 1));
    plan_trait(p, x, y - 0.30f * k, x, y + 0.05f * k, 0.03f, plan_ton(p, c, 0.8f));   // la verrière
    if (i->genre != ARWING) return;
    for (int cote = 0; cote < 2; cote++) {
        const float s = cote ? 1 : -1;
        const int etat = i->aile[cote];
        const float *const f = etat == 2 ? moignon : aile;
        for (int n = 0; n < 6; n++) xy[2 * n] = x + s * f[2 * n] * k, xy[2 * n + 1] = y + f[2 * n + 1] * k;
        const uint32_t a = etat ? T_ROUGE : T_VERT;
        const float vif = etat ? 0.55f + 0.45f * battement(i->t, 1.6f) : 1;
        plan_plein(p, xy, 6, plan_ton(p, a, (etat ? 0.34f : 0.14f) * vif));
        plan_ligne(p, xy, 6, 1, 0.011f, plan_ton(p, a, vif));
        if (etat == 2) {   // ce qui manque
            const float bout[8] = {x + s * 0.52f * k, y + 0.09f * k, x + s * 1.0f * k, y + 0.62f * k, x + s * 0.98f * k, y + 0.74f * k, x + s * 0.50f * k, y + 0.48f * k};
            plan_ligne(p, bout, 4, 1, 0.006f, plan_ton(p, T_ROUGE, 0.35f * vif));
        }
    }
}

static void ecran_gauche(const Plan *p, const Instruments *i) {
    const float l = p->d - p->g, h = p->bas, g = p->g + 0.05f * l, d = p->d - 0.05f * l, mx = (g + d) / 2;
    const float alerte = i->bouclier <= 0.25f ? battement(i->t, 2) : 0;
    plan_verre(p, i->t);
    if (alerte > 0 || i->touche > 0) plan_boite(p, 0, 0, p->l, h < 1 ? h + 0.02f : 1, plan_ton(p, T_ROUGE, fmaxf(0.10f * alerte, 0.22f * i->touche)));
    const uint32_t vert = plan_ton(p, T_VERT, 0.95f), pale = plan_ton(p, T_PALE, 1), sombre = plan_ton(p, T_VERT, 0.22f);

    // le bouclier : dix cases et un nombre
    const uint32_t ton = ton_niveau(i->bouclier);
    const float y0 = 0.045f * h, y1 = y0 + 0.115f * h, nb = 10, xn = d - 0.24f * l, pas = (xn - g) / nb;
    for (int n = 0; n < 10; n++) {
        const float k = borne(i->bouclier * nb - (float)n, 0, 1), x = g + pas * (float)n;
        plan_boite(p, x, y0, x + pas * 0.78f, y1, sombre);
        if (k > 0) plan_boite(p, x, y1 - (y1 - y0) * k, x + pas * 0.78f, y1, plan_ton(p, ton, 0.95f));
    }
    plan_nombre(p, d, y0, y1 - y0, 1, plan_ton(p, melange(ton, 0xFFFFFF, 0.35f), 1), (int)ceilf(i->bouclier * 100 - 0.01f));

    // le vaisseau, entre la charge du laser et la propulsion
    const float haut = 0.22f * h, bas = 0.74f * h, my = (haut + bas) / 2;
    silhouette(p, i, mx, my + 0.03f * h, fminf(0.30f * l, 0.27f * h));
    const float lb = 0.055f * l;
    plan_cadre(p, g, haut, g + lb, bas, 0.006f, plan_ton(p, T_VERT, 0.55f));   // la charge
    if (i->charge > 0.01f) {
        const int prete = i->charge >= 0.66f;
        plan_boite(p, g + 0.012f * l, bas - 0.01f * h - (bas - haut - 0.02f * h) * borne(i->charge, 0, 1), g + lb - 0.012f * l, bas - 0.01f * h,
                   plan_ton(p, prete ? T_PALE : T_VERT, prete ? 0.7f + 0.3f * battement(i->t, 6) : 0.8f));
    }
    const uint32_t feu = i->surchauffe ? T_ROUGE : i->pousse ? T_ORANGE : i->freine ? T_BLEU : T_VERT;
    plan_cadre(p, d - lb, haut, d, bas, 0.006f, plan_ton(p, feu, 0.55f));      // la propulsion
    plan_boite(p, d - lb + 0.012f * l, bas - 0.01f * h - (bas - haut - 0.02f * h) * borne(i->energie, 0, 1), d - 0.012f * l, bas - 0.01f * h, plan_ton(p, feu, i->surchauffe ? 0.5f + 0.5f * battement(i->t, 3) : 0.8f));
    plan_texte(p, g, bas + 0.025f * h, 0.055f * h, -1, vert, "L");
    plan_texte(p, d, bas + 0.025f * h, 0.055f * h, 1, vert, i->surchauffe ? "HOT" : i->pousse ? "BST" : i->freine ? "BRK" : "E");
    for (int n = 0; n < 3; n++) {   // le laser : un, deux ou trois traits au nez
        const float x = mx + ((float)n - 1) * 0.055f * l;
        plan_boite(p, x - 0.012f * l, haut - 0.015f * h, x + 0.012f * l, haut + 0.045f * h, n <= i->laser ? plan_ton(p, i->laser == 2 ? T_BLEU : T_VERT, 1) : sombre);
    }

    // en bas : les bombes, les anneaux, les ennemis abattus
    const float yb = 0.86f * h, ht = 0.10f * h;
    float x = g;
    if (i->bombes >= 0) {
        plan_rond(p, x + 0.035f * l, yb + ht / 2, 0.034f * l, 0, plan_ton(p, i->bombes ? T_ROUGE : T_GRIS, i->bombes ? 0.95f : 0.35f));
        plan_nombre(p, x + 0.095f * l, yb, ht, -1, i->bombes ? pale : plan_ton(p, T_GRIS, 0.5f), i->bombes);
        x += 0.30f * l;
    }
    for (int n = 0; n < 3; n++)
        plan_rond(p, x + 0.045f * l + 0.10f * l * (float)n, yb + ht / 2, 0.036f * l, 0.013f, plan_ton(p, T_OR, n < i->anneaux ? 1 : 0.25f));
    plan_nombre(p, d, yb, ht, 1, pale, i->abattus);
}

// -------------------------------------------------------------------------------------------------------------- l'écran droit

static uint32_t ton_echo(int genre) {
    static const uint32_t tons[] = {[E_ENNEMI] = T_ROUGE, [E_CIBLE] = T_JAUNE, [E_BOSS] = T_ROUGE, [E_AMI] = T_BLEU, [E_OBJET] = T_OR, [E_TIR] = T_ORANGE};
    return tons[genre];
}
static void ecran_droit(const Plan *p, const Instruments *i) {
    const float l = p->d - p->g, h = p->bas, g = p->g + 0.05f * l;
    plan_verre(p, i->t);
    // le radar, vu de dessus : le vaisseau au milieu en zone ouverte, plus bas sur un trajet, où presque tout est devant
    const float r = fminf(0.46f * l, 0.375f * h), x = (p->g + p->d) / 2, y = 0.035f * h + r;
    plan_rond(p, x, y, r, 0, plan_ton(p, T_VERT, 0.07f));
    plan_rond(p, x, y, r, 0.011f, plan_ton(p, T_VERT, 0.85f));
    const float my = i->libre ? y : y + 0.62f * r, ech = i->libre ? r : 1.58f * r;
    for (int n = 1; n < 4; n++) {   // les distances, jusqu'au bord du cercle
        const float rr = ech * (float)n / 4;
        if (i->libre) plan_rond(p, x, my, rr, 0.005f, plan_ton(p, T_VERT, 0.28f));
        else plan_arc_dans(p, x, my, rr, x, y, r, 0.005f, plan_ton(p, T_VERT, 0.28f));
    }
    const float vise = 0.42f;   // ce que l'on voit devant soi : 40 degrés de chaque côté
    for (int s = -1; s <= 1; s += 2) {
        float k = ech;
        for (int n = 0; n < 8; n++) {   // jusqu'au cercle
            const float ex = (float)s * sinf(vise) * k, ey = my - cosf(vise) * k - y;
            if (ex * ex + ey * ey <= r * r) break;
            k *= 0.95f;
        }
        plan_trait(p, x, my, x + (float)s * sinf(vise) * k, my - cosf(vise) * k, 0.005f, plan_ton(p, T_VERT, 0.35f));
    }
    const float triangle[6] = {x, my - 0.045f * l, x + 0.03f * l, my + 0.03f * l, x - 0.03f * l, my + 0.03f * l};
    plan_plein(p, triangle, 3, plan_ton(p, T_PALE, 1));
    for (int passe = 0; passe < 2; passe++)   // la cible et les boss par-dessus
        for (int n = 0; n < i->nechos && n < ECHOS_MAX; n++) {
            const Echo *e = &i->echo[n];
            const int gros = e->genre == E_CIBLE || e->genre == E_BOSS;
            if (gros != passe || e->genre > E_TIR) continue;
            float ex = e->x * ech, ey = my - e->y * ech - y;
            const float loin = sqrtf(ex * ex + ey * ey), max = r * 0.93f;
            if (loin > max) {   // hors du radar : au bord, plus pâle, seulement ce qui compte
                if (!gros && e->genre != E_AMI) continue;
                ex *= max / loin, ey *= max / loin;
            }
            const uint32_t ton = ton_echo(e->genre);
            const float a = loin > max ? 0.6f : 1, t = (e->genre == E_BOSS ? 0.042f : gros ? 0.034f : e->genre == E_TIR ? 0.013f : 0.021f) * l;
            const float px = x + ex, py = y + ey, dh = borne(e->h * ech, -0.12f * r, 0.12f * r);
            if (fabsf(e->h) > 0.03f && e->genre != E_TIR) plan_trait(p, px, py, px, py - dh, 0.005f, plan_ton(p, ton, 0.55f * a));   // plus haut ou plus bas que soi
            if (e->genre == E_ENNEMI || e->genre == E_TIR) plan_boite(p, px - t, py - t, px + t, py + t, plan_ton(p, ton, a));
            else if (e->genre == E_AMI) {
                const float f[6] = {px, py - 1.3f * t, px + 1.1f * t, py + t, px - 1.1f * t, py + t};
                plan_plein(p, f, 3, plan_ton(p, ton, a));
            } else {
                const float f[8] = {px, py - 1.3f * t, px + 1.3f * t, py, px, py + 1.3f * t, px - 1.3f * t, py};
                plan_plein(p, f, 4, plan_ton(p, ton, a));
            }
            if (e->genre == E_CIBLE) plan_rond(p, px, py, 0.060f * l * (1 + 0.15f * battement(i->t, 1.5f)), 0.009f, plan_ton(p, ton, a));
        }
    // les équipiers : l'initiale et le bouclier
    static const char *const nom[3] = {"F", "S", "P"};
    const float y0 = y + r + 0.045f * h, ht = 0.085f * h, large = 0.9f * l / 3;
    for (int n = 0; n < 3; n++) {
        const float x0 = g + large * (float)n, k = borne(i->equipier[n].vie, 0, 1);
        const int la = i->equipier[n].la;
        const uint32_t ton = !la ? T_GRIS : ton_niveau(k);
        plan_texte(p, x0, y0, ht, -1, plan_ton(p, la ? T_BLEU : T_GRIS, la ? 1 : 0.4f), nom[n]);
        const float xb = x0 + plan_largeur("F", ht) + 0.03f * l, xf = x0 + large - 0.035f * l;
        plan_cadre(p, xb, y0 + ht * 0.2f, xf, y0 + ht * 0.8f, 0.005f, plan_ton(p, ton, 0.5f));
        if (la && k > 0) plan_boite(p, xb, y0 + ht * 0.2f, xb + (xf - xb) * k, y0 + ht * 0.8f, plan_ton(p, ton, k > 0.25f ? 0.9f : 0.5f + 0.5f * battement(i->t, 2)));
    }
}

// ----------------------------------------------------------------------------------------------------------- l'écran du milieu

// Petit : un mot, un nombre, une barre
static void nombre_court(char s[8], float d) {
    if (d < 1000) snprintf(s, 8, "%d", (int)(d / 10) * 10);
    else snprintf(s, 8, "%.1fK", (double)borne(d, 0, 99000) / 1000);
}
static uint32_t ton_cible(const Instruments *i) { return i->ferme ? T_GRIS : i->atteint ? T_ORANGE : T_JAUNE; }
static void ecran_milieu(const Plan *p, const Instruments *i) {
    const float l = p->l, g = 0.06f * l, d = l - g;
    plan_verre(p, i->t);
    const char *mot = i->bouclier <= 0.25f && battement(i->t, 1) > 0.5f ? "SHIELD" : i->verrou ? i->ferme ? "CLOSED" : i->bombe ? "BOMB" : i->cachee ? "HIDDEN" : "LOCK"
                      : i->cherche ? "SEARCH" : i->ralenti == 2 ? "SLOW" : i->surchauffe ? "HOT" : i->libre ? "FREE" : "ROUTE";
    const uint32_t ton = !strcmp(mot, "SHIELD") || !strcmp(mot, "HOT") ? T_ROUGE : i->verrou ? ton_cible(i) : i->cherche ? T_PALE : i->ralenti == 2 ? T_BLEU : T_VERT;
    plan_texte(p, l / 2, strlen(mot) > 5 ? 0.14f : 0.11f, strlen(mot) > 5 ? 0.25f : 0.30f, 0, plan_ton(p, ton, i->cherche && !i->verrou ? 0.5f + 0.5f * battement(i->t, 2) : 1), mot);
    if (i->verrou) {
        char s[8];
        nombre_court(s, i->dist);
        plan_texte(p, l / 2, 0.51f, 0.22f, 0, plan_ton(p, T_PALE, 1), s);
    } else {   // trois voyants : le laser, la charge, la propulsion
        const uint32_t voyants[3] = {i->laser == 2 ? T_BLEU : T_VERT, i->charge >= 0.66f ? T_PALE : T_VERT, i->surchauffe ? T_ROUGE : i->pousse ? T_ORANGE : T_VERT};
        const float vifs[3] = {1, i->charge > 0.05f ? 1 : 0.25f, i->pousse || i->surchauffe || i->energie < 0.99f ? 1 : 0.35f};
        for (int n = 0; n < 3; n++) plan_boite(p, g + (d - g) * ((float)n + 0.12f) / 3, 0.55f, g + (d - g) * ((float)n + 0.88f) / 3, 0.70f, plan_ton(p, voyants[n], 0.9f * vifs[n]));
    }
    // la barre : la vie de la cible, sinon la réserve du ralenti
    const float k = i->verrou && i->vie >= 0 ? i->vie : i->ralenti ? i->reserve : -1;
    if (k >= 0) {
        plan_boite(p, g, 0.80f, d, 0.91f, plan_ton(p, T_VERT, 0.2f));
        plan_boite(p, g, 0.80f, g + (d - g) * borne(k, 0, 1), 0.91f, plan_ton(p, i->verrou && i->vie >= 0 ? ton : k < 0.25f ? T_ROUGE : T_BLEU, 0.95f));
    }
}

// ------------------------------------------------------------------------------------------------------------- le viseur du verre

// Un plan de verre à côté du réticule : la cible en fil de fer, telle qu'elle est tournée, et ce que l'on sait d'elle
static void viseur(const Plan *p, const Instruments *i) {
    const float l = p->l;
    const uint32_t ton = i->verrou ? ton_cible(i) : T_VERT;
    const float ouvre = i->verrou ? borne(i->age / 0.18f, 0, 1) : 1;
    plan_boite(p, 0, 0, l, 1, plan_ton(p, T_FOND, 0.30f));
    // le cadre : quatre équerres
    const float b = 0.10f;
    for (int n = 0; n < 4; n++) {
        const float x = n & 1 ? l : 0, y = n & 2 ? 1 : 0, sx = n & 1 ? -1 : 1, sy = n & 2 ? -1 : 1;
        const float xy[6] = {x + sx * b, y, x, y, x, y + sy * b};
        plan_ligne(p, xy, 3, 0, 0.012f, plan_ton(p, ton, 0.9f));
    }
    // l'image de la cible
    const float cx = l / 2, cy = 0.44f, r = fminf(0.33f, 0.42f * l);
    if (i->verrou) {
        plan_rond(p, cx, cy, r * 1.12f, 0.004f, plan_ton(p, ton, 0.35f));
        for (int n = 0; n < 4; n++) {   // des repères qui tournent
            const float a = i->t * 0.7f + (float)n * TOUR / 4;
            plan_arc(p, cx, cy, r * 1.12f, a, a + 0.35f, 0.012f, plan_ton(p, ton, 0.8f));
        }
        for (int n = 0; n < i->nfils && n < FILS_MAX; n++) {
            const Fil *f = &i->fil[n];
            float s[8][2];
            for (int k = 0; k < 8; k++) {   // un peu de perspective : ce qui est loin est plus petit
                const float e = r * ouvre / (1 + 0.28f * borne(f->coin[k].z, -1.5f, 1.5f));
                s[k][0] = cx + f->coin[k].x * e, s[k][1] = cy - f->coin[k].y * e;
            }
            static const uint8_t tour[2][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}};   // les coins : bit 0 x, bit 1 y, bit 2 z
            const uint32_t q = plan_ton(p, f->visee ? T_ORANGE : i->partie >= 0 ? T_VERT : ton, f->visee ? 1 : 0.75f);
            const float ep = f->visee ? 0.012f : 0.007f;
            for (int face = 0; face < 2; face++) {
                float xy[8];
                for (int k = 0; k < 4; k++) xy[2 * k] = s[tour[face][k]][0], xy[2 * k + 1] = s[tour[face][k]][1];
                plan_plein(p, xy, 4, plan_ton(p, f->visee ? T_ORANGE : ton, f->visee ? 0.16f : 0.05f));
                plan_ligne(p, xy, 4, 1, ep, q);
            }
            for (int k = 0; k < 4; k++) plan_trait(p, s[k][0], s[k][1], s[k + 4][0], s[k + 4][1], ep, q);
        }
        if (!i->nfils) {   // pas de boîte connue : un losange
            const float k = r * 0.5f * ouvre, xy[8] = {cx, cy - k, cx + k, cy, cx, cy + k, cx - k, cy};
            plan_ligne(p, xy, 4, 1, 0.012f, plan_ton(p, ton, 1));
        }
        char s[24];
        plan_texte(p, 0.03f, 0.03f, 0.065f, -1, plan_ton(p, T_PALE, 1), i->quoi);
        nombre_court(s, i->dist);
        plan_texte(p, 0.03f, 0.885f, 0.080f, -1, plan_ton(p, ton, 1), s);
        const char *mot = i->ferme ? "CLOSED" : i->cachee ? "HIDDEN" : i->bombe ? "BOMB" : i->atteint ? "IN RANGE" : i->a_portee > 1 ? "FAR" : "AIM";
        plan_texte(p, l - 0.03f, 0.885f, 0.065f, 1, plan_ton(p, ton, 1), mot);
        if (i->vie >= 0) {
            plan_boite(p, 0.03f, 0.825f, l - 0.03f, 0.855f, plan_ton(p, ton, 0.22f));
            plan_boite(p, 0.03f, 0.825f, 0.03f + (l - 0.06f) * borne(i->vie, 0, 1), 0.855f, plan_ton(p, ton, 0.95f));
        }
    } else {
        const float a = i->t * (i->cherche ? 2.4f : 0.5f);
        plan_rond(p, cx, cy, r * 0.8f, 0.005f, plan_ton(p, ton, 0.35f));
        plan_arc(p, cx, cy, r * 0.8f, a, a + 1.1f, 0.014f, plan_ton(p, ton, 0.8f));
        plan_trait(p, cx - r * 0.25f, cy, cx + r * 0.25f, cy, 0.005f, plan_ton(p, ton, 0.5f));
        plan_trait(p, cx, cy - r * 0.25f, cx, cy + r * 0.25f, 0.005f, plan_ton(p, ton, 0.5f));
        plan_texte(p, cx, 0.86f, 0.075f, 0, plan_ton(p, ton, 0.9f), i->cherche ? "SEARCHING" : "NO TARGET");
    }
    if (i->ralenti) {   // la réserve du ralenti, le long du bord
        const float k = borne(i->reserve, 0, 1);
        const uint32_t q = k < 0.25f ? T_ROUGE : T_BLEU;
        plan_boite(p, l + 0.03f, 0, l + 0.055f, 1, plan_ton(p, q, 0.18f));
        plan_boite(p, l + 0.03f, 1 - k, l + 0.055f, 1, plan_ton(p, q, i->ralenti == 2 ? 1 : 0.7f));
    }
}

// ------------------------------------------------------------------------------------------------------------- à leur place

// L'œil et les écrans, dans le repère du cockpit (l'avant est -x, la droite +y, le haut +z) : lus dans le modèle et la caméra.
static const V3 kOeil = {4.14f, 0, 17.58f};
#define DEMI_CHAMP 0.41421356f   // tan(45° / 2) : la hauteur de l'image, quelle que soit sa largeur
static const struct { V3 coin[4]; float l; } kEcrans[3] = {   // haut gauche, haut droit, bas droit, bas gauche, vus de l'œil
    {{{-5.50f, -5.73f, 14.89f}, {-5.50f, -4.08f, 14.89f}, {-3.52f, -4.08f, 14.00f}, {-3.52f, -5.73f, 14.00f}}, 0.76f},
    {{{-7.45f, -0.64f, 14.37f}, {-7.45f, 0.64f, 14.37f}, {-7.05f, 0.64f, 13.71f}, {-7.05f, -0.64f, 13.71f}}, 1.66f},
    {{{-5.50f, 4.08f, 14.89f}, {-5.50f, 5.73f, 14.89f}, {-3.52f, 5.73f, 14.00f}, {-3.52f, 4.08f, 14.00f}}, 0.76f},
};
static void vers_image(const SarHudCanvas *c, V3 p, float *s) {   // en pixels ; devant l'œil seulement
    const float loin = fmaxf(kOeil.x - p.x, 0.1f), k = c->height / 2 / (loin * DEMI_CHAMP);
    s[0] = c->width / 2 + (p.y - kOeil.y) * k, s[1] = c->height / 2 - (p.z - kOeil.z) * k;
}
static void tableau_dessiner(const SarHudCanvas *c, const Instruments *i, int ecrans, int verre) {
    Plan p;
    float q[8];
    for (int e = 0; ecrans && e < 3; e++) {
        for (int k = 0; k < 4; k++) vers_image(c, kEcrans[e].coin[k], q + 2 * k);
        if (!plan_poser(&p, c, q, kEcrans[e].l, 1)) continue;
        if (e == 0) ecran_gauche(&p, i);
        else if (e == 1) ecran_milieu(&p, i);
        else ecran_droit(&p, i);
    }
    // le viseur : un verre au-dessus du tableau, à droite du réticule, tourné un peu vers le pilote
    const float u = c->height, x = c->width / 2 + 0.27f * u, y = 0.42f * u, h = 0.25f * u;
    const float v[8] = {x, y + 0.010f * u, x + 0.21f * u, y, x + 0.21f * u, y + h, x, y + h - 0.010f * u};
    if (verre && plan_poser(&p, c, v, 0.86f, 0.92f)) viseur(&p, i);
}
#endif
