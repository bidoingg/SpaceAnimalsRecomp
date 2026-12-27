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
    float bouclier, points;              // 0 à 1 ; ce qu'il en reste : 255 au départ
    int renfort;                         // trois anneaux d'or : jusqu'à 383
    int laser;                           // 0 simple, 1 double, 2 hyper
    int aile[2];                         // gauche, droite : 0 intacte, 1 abîmée, 2 arrachée
    int bombes, anneaux, abattus;        // bombes -1 : ce véhicule n'en a pas
    float charge, energie;               // du laser ; de la propulsion : 1 pleine
    int pousse, freine, froid, surchauffe;   // froid : il refuse, le temps de se remplir ; surchauffe : il a été vidé
    float touche;                        // 1 à l'instant d'un choc, puis 0
    struct { int la; float vie; } equipier[3];   // Falco, Slippy, Peppy ; la : 1 il vole ici, 0 il est ailleurs, -1 abattu
    int radio;                           // le jeu montre un message sur l'écran du milieu
    int nechos;
    float portee;                        // du radar, unités du jeu
    int bord;                            // une zone ouverte a un bord, où le jeu fait demi-tour : ses coins, à droite et devant
    float coin[4][2];
    Echo echo[ECHOS_MAX];
    int permis;                          // une cible peut être verrouillée, là, maintenant
    int verrou, cherche, seul, atteint, ferme, bombe, cachee, partie;   // la cible ; seul : le mod la suit de lui-même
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
    float a[2], b[2], d2[2], e[2];
    plan_point(p, 0, 0.5f, a), plan_point(p, l, 0.5f, b), plan_point(p, l / 2, 0, d2), plan_point(p, l / 2, 1, e);
    p->px = fminf(sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])) / l, sqrtf((e[0] - d2[0]) * (e[0] - d2[0]) + (e[1] - d2[1]) * (e[1] - d2[1])));
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) x0 = fminf(x0, q[2 * i]), x1 = fmaxf(x1, q[2 * i]), y0 = fminf(y0, q[2 * i + 1]), y1 = fmaxf(y1, q[2 * i + 1]);
    return p->px > 20 && x0 < c->width && x1 > 0 && y0 < c->height && y1 > 0;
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
// Les seuils du jeu pour le bouclier : jaune (170 sur 255, 234 sur 383), rouge (85), puis il clignote (64)
static uint32_t ton_bouclier(const Instruments *i) { return i->bouclier < (i->renfort ? 0.222f : 0.333f) ? T_ROUGE : i->bouclier < (i->renfort ? 0.611f : 0.667f) ? T_JAUNE : T_VERT; }
static int bouclier_bas(const Instruments *i) { return i->bouclier < (i->renfort ? 0.167f : 0.251f); }
static int bouclier_dit(const Instruments *i) { return (int)ceilf(i->bouclier * (i->renfort ? 150 : 100) - 0.01f); }   // 100 : plein ; 150 avec trois anneaux d'or
#define CHARGE_PRETE 0.4719f   // un tir chargé part à partir de là

// Le verre : il couvre l'animation que le jeu y montre
static void plan_verre(const Plan *p, float t) {
    plan_boite(p, 0, 0, p->l, 1, plan_ton(p, T_FOND, 0.97f));
    for (int i = 0; i < 4; i++)   // plus clair vers le haut
        plan_boite(p, 0, (float)i / 4, p->l, (float)(i + 1) / 4, plan_ton(p, T_VERT, 0.045f - 0.01f * (float)i));
    const float y = fmodf(t * 0.22f, 1.25f);   // le balayage de l'écran
    if (y < 0.95f) plan_boite(p, 0, y, p->l, y + 0.05f, plan_ton(p, T_VERT, 0.035f));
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
    const uint32_t c = melange(ton_bouclier(i), T_ROUGE, choc);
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

// Une jauge : son nom s'il y a la place, puis une barre
static void rangee(const Plan *p, float g, float d, float y, float h, const char *nom, float k, uint32_t ton, float vif) {
    const float x = d - g > 0.75f ? g + plan_largeur("CHARGE", h) + 0.08f : g, e = 0.018f;
    if (x > g) plan_texte(p, g, y, h, -1, plan_ton(p, ton, 0.9f), nom);
    plan_cadre(p, x, y, d, y + h, 0.008f, plan_ton(p, ton, 0.5f));
    if (k > 0.01f) plan_boite(p, x + e, y + e, x + e + (d - x - 2 * e) * borne(k, 0, 1), y + h - e, plan_ton(p, ton, 0.9f * vif));
}
// Le bord de cet écran qui est près du pilote est à droite, l'autre peut sortir de l'image : le vaisseau à droite, les jauges à
// côté, dans la largeur qui reste (p->l va de 1,3 à 3).
static void ecran_gauche(const Plan *p, const Instruments *i) {
    const float l = p->l, g = 0.07f, d = l - 1.0f, mx = l - 0.50f, large = d - g;
    const uint32_t pale = plan_ton(p, T_PALE, 1), sombre = plan_ton(p, T_VERT, 0.22f), ton = ton_bouclier(i);
    const float vif = bouclier_bas(i) ? 0.35f + 0.65f * battement(i->t, 2) : 1;

    // le vaisseau, le niveau du laser à son nez
    silhouette(p, i, mx, 0.60f, 0.43f);
    for (int n = 0; n < 3; n++) {
        const float x = mx - 0.06f + ((float)n - 1) * 0.09f;
        plan_boite(p, x - 0.025f, 0.03f, x + 0.025f, 0.10f, n <= i->laser ? plan_ton(p, i->laser == 2 ? T_BLEU : T_VERT, 1) : sombre);
    }

    // les ennemis abattus à côté, comme le jeu les écrit ; les anneaux d'or sous les tuyères
    char abattus[8];
    snprintf(abattus, sizeof abattus, "%03d", i->abattus);
    plan_texte(p, l - 0.04f, 0.03f, 0.125f, 1, pale, abattus);
    for (int n = 0; n < 3; n++) plan_rond(p, mx + 0.115f * ((float)n - 1), 0.935f, 0.040f, n < i->anneaux ? 0.022f : 0.014f, plan_ton(p, T_OR, n < i->anneaux ? 1 : 0.28f));

    // le bouclier : un nombre et dix cases
    const int cote = large > 1.0f;   // à côté du nombre, ou dessous
    const float x0 = cote ? g + 0.62f : g, y0 = cote ? 0.08f : 0.32f, y1 = cote ? 0.27f : 0.40f, pas = (d - x0) / 10;
    plan_nombre(p, g, 0.07f, 0.20f, -1, plan_ton(p, melange(ton, 0xFFFFFF, 0.3f), vif), bouclier_dit(i));
    for (int n = 0; n < 10; n++) {
        const float k = borne(i->bouclier * 10 - (float)n, 0, 1), x = x0 + pas * (float)n;
        plan_boite(p, x, y0, x + pas * 0.78f, y1, sombre);
        if (k > 0) plan_boite(p, x, y1 - (y1 - y0) * k, x + pas * 0.78f, y1, plan_ton(p, ton, 0.95f * vif));
    }
    // la propulsion, la charge du laser
    const uint32_t feu = i->surchauffe ? T_ROUGE : i->pousse ? T_ORANGE : i->freine ? T_BLEU : i->froid ? T_JAUNE : T_VERT;
    const int prete = i->charge >= CHARGE_PRETE;
    const float yp = cote ? 0.38f : 0.48f, yc = cote ? 0.57f : 0.62f, h = cote ? 0.13f : 0.10f;
    rangee(p, g, d, yp, h, "BOOST", i->energie, feu, i->surchauffe ? 0.4f + 0.6f * battement(i->t, 3) : 1);
    rangee(p, g, d, yc, h, "CHARGE", i->charge, prete ? T_PALE : i->laser == 2 ? T_BLEU : T_VERT, prete ? 0.7f + 0.3f * battement(i->t, 6) : 1);

    // les bombes
    const float yb = 0.78f, ht = 0.15f, x = g;
    if (i->bombes >= 0) {
        plan_rond(p, x + 0.06f, yb + ht / 2, 0.058f, 0, plan_ton(p, i->bombes ? T_ROUGE : T_GRIS, i->bombes ? 0.95f : 0.35f));
        plan_nombre(p, x + 0.16f, yb, ht, -1, i->bombes ? pale : plan_ton(p, T_GRIS, 0.5f), i->bombes);
    }
}

// -------------------------------------------------------------------------------------------------------------- l'écran droit

static uint32_t ton_echo(int genre) {
    static const uint32_t tons[] = {[E_ENNEMI] = T_ROUGE, [E_CIBLE] = T_JAUNE, [E_BOSS] = T_ROUGE, [E_AMI] = T_BLEU, [E_OBJET] = T_OR, [E_TIR] = T_ORANGE};
    return tons[genre];
}
// Un trait, seulement ce qui en est dans le cercle (X, Y, R)
static void plan_corde(const Plan *p, float x0, float y0, float x1, float y1, float X, float Y, float R, float ep, uint32_t col) {
    const float dx = x1 - x0, dy = y1 - y0, ox = x0 - X, oy = y0 - Y, a = dx * dx + dy * dy, b = ox * dx + oy * dy, k = b * b - a * (ox * ox + oy * oy - R * R);
    if (!(a > 1e-8f) || !(k > 0)) return;
    const float t0 = fmaxf((-b - sqrtf(k)) / a, 0), t1 = fminf((-b + sqrtf(k)) / a, 1);
    if (t0 < t1) plan_trait(p, x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, ep, col);
}
// Le bord de cet écran qui est près du pilote est à gauche : le radar est là, les équipiers à côté.
static void ecran_droit(const Plan *p, const Instruments *i) {
    const float l = p->l, r = 0.455f, x = 0.50f, y = 0.50f;
    // le radar, vu de dessus : le vaisseau au milieu en zone ouverte, plus bas sur un trajet, où presque tout est devant
    plan_rond(p, x, y, r, 0, plan_ton(p, T_VERT, 0.07f));
    plan_rond(p, x, y, r, 0.014f, plan_ton(p, T_VERT, 0.85f));
    const float my = i->libre ? y : y + 0.62f * r, ech = i->libre ? r : 1.58f * r;
    for (int n = 1; n < 4; n++) {   // les distances, jusqu'au bord du cercle
        const float rr = ech * (float)n / 4;
        if (i->libre) plan_rond(p, x, my, rr, 0.007f, plan_ton(p, T_VERT, 0.25f));
        else plan_arc_dans(p, x, my, rr, x, y, r, 0.007f, plan_ton(p, T_VERT, 0.25f));
    }
    const float vise = atanf(p->c->width / p->c->height * tanf(22.5f / DEG));   // ce que l'image montre, de chaque côté
    for (int s = -1; s <= 1; s += 2) plan_corde(p, x, my, x + (float)s * sinf(vise) * 3 * r, my - cosf(vise) * 3 * r, x, y, r, 0.007f, plan_ton(p, T_VERT, 0.35f));
    for (int n = 0; i->bord && n < 4; n++) {   // le bord de la zone
        const float *a = i->coin[n], *b = i->coin[(n + 1) & 3];
        plan_corde(p, x + a[0] * ech, my - a[1] * ech, x + b[0] * ech, my - b[1] * ech, x, y, r, 0.014f, plan_ton(p, T_ORANGE, 0.7f));
    }
    const float triangle[6] = {x, my - 0.055f, x + 0.036f, my + 0.036f, x - 0.036f, my + 0.036f};
    plan_plein(p, triangle, 3, plan_ton(p, T_PALE, 1));
    for (int passe = 0; passe < 2; passe++)   // la cible et les boss par-dessus
        for (int n = 0; n < i->nechos && n < ECHOS_MAX; n++) {
            const Echo *e = &i->echo[n];
            const int gros = e->genre == E_CIBLE || e->genre == E_BOSS;
            if (gros != passe || e->genre > E_TIR) continue;
            float ex = e->x * ech, ey = my - e->y * ech - y;
            const float loin = sqrtf(ex * ex + ey * ey), max = r * 0.93f;
            if (loin > max) {   // hors du radar : au bord, plus pâle, seulement ce qui compte. Dans la même direction, vue du vaisseau
                if (!gros && e->genre != E_AMI) continue;
                const float oy = my - y, dy = ey - oy, aa = ex * ex + dy * dy, bb = oy * dy, k = aa > 1e-8f ? (-bb + sqrtf(fmaxf(bb * bb - aa * (oy * oy - max * max), 0))) / aa : 0;
                ex *= k, ey = oy + dy * k;
            }
            const uint32_t ton = ton_echo(e->genre);
            const float a = loin > max ? 0.6f : 1, t = e->genre == E_BOSS ? 0.052f : gros ? 0.044f : e->genre == E_TIR ? 0.016f : 0.026f;
            const float px = x + ex, py = y + ey, dh = borne(e->h * ech, -0.12f * r, 0.12f * r);
            if (fabsf(e->h) > 0.03f && e->genre != E_TIR) plan_trait(p, px, py, px, py - dh, 0.007f, plan_ton(p, ton, 0.55f * a));   // plus haut ou plus bas que soi
            if (e->genre == E_ENNEMI || e->genre == E_TIR) plan_boite(p, px - t, py - t, px + t, py + t, plan_ton(p, ton, a));
            else if (e->genre == E_AMI) {
                const float f[6] = {px, py - 1.3f * t, px + 1.1f * t, py + t, px - 1.1f * t, py + t};
                plan_plein(p, f, 3, plan_ton(p, ton, a));
            } else {
                const float f[8] = {px, py - 1.3f * t, px + 1.3f * t, py, px, py + 1.3f * t, px - 1.3f * t, py};
                plan_plein(p, f, 4, plan_ton(p, ton, a));
            }
            if (e->genre == E_CIBLE) plan_rond(p, px, py, 0.075f * (1 + 0.15f * battement(i->t, 1.5f)), 0.012f, plan_ton(p, ton, a));
        }
    // les équipiers : le nom, ou son initiale, et le bouclier
    static const char *const nom[3] = {"FALCO", "SLIPPY", "PEPPY"};
    const float g = 1.04f, d = l - 0.07f, ht = 0.15f;
    if (d - g < 0.25f) return;
    const int entier = d - g > 1.25f;
    for (int n = 0; n < 3; n++) {
        const float y0 = 0.12f + 0.30f * (float)n, k = borne(i->equipier[n].vie, 0, 1);
        const int etat = i->equipier[n].la, la = etat > 0;
        const uint32_t ton = la ? ton_niveau(k) : etat < 0 ? T_ROUGE : T_GRIS;
        const char court[2] = {nom[n][0], 0};
        plan_texte(p, g, y0, ht, -1, plan_ton(p, la ? T_BLEU : ton, la ? 1 : 0.55f), entier ? nom[n] : court);
        const float xb = g + (entier ? plan_largeur("SLIPPY", ht) + 0.08f : 0.16f);
        plan_cadre(p, xb, y0 + 0.02f, d, y0 + ht - 0.02f, 0.008f, plan_ton(p, ton, 0.5f));
        if (la && k > 0) plan_boite(p, xb + 0.015f, y0 + 0.035f, xb + 0.015f + (d - xb - 0.03f) * k, y0 + ht - 0.035f, plan_ton(p, ton, k > 0.25f ? 0.9f : 0.5f + 0.5f * battement(i->t, 2)));
        else if (!etat && k > 0) plan_boite(p, xb + 0.015f, y0 + 0.035f, xb + 0.015f + (d - xb - 0.03f) * k, y0 + ht - 0.035f, plan_ton(p, ton, 0.35f));   // ailleurs
        else if (etat < 0) plan_trait(p, g - 0.02f, y0 + ht / 2, d, y0 + ht / 2, 0.012f, plan_ton(p, ton, 0.8f));                                          // abattu : rayé
    }
}

// ----------------------------------------------------------------------------------------------------------- l'écran du milieu

// Petit : un mot, un nombre, une barre
static void nombre_court(char s[8], float d) {
    if (d < 1000) snprintf(s, 8, "%d", (int)(borne(d, 0, 999) / 10) * 10);
    else snprintf(s, 8, "%.1fK", (double)borne(d, 0, 99000) / 1000);
}
static uint32_t ton_cible(const Instruments *i) { return i->ferme ? T_GRIS : i->atteint ? T_ORANGE : T_JAUNE; }
static void ecran_milieu(const Plan *p, const Instruments *i) {
    const float l = p->l, g = 0.06f * l, d = l - g;
    if (bouclier_bas(i) && battement(i->t, 1) > 0.5f) {   // une demi-seconde sur deux : le mot, et ce qui en reste
        const uint32_t q = plan_ton(p, T_ROUGE, 1);
        plan_texte(p, l / 2, 0.14f, 0.25f, 0, q, "SHIELD");
        plan_nombre(p, l / 2, 0.51f, 0.22f, 0, plan_ton(p, T_PALE, 1), bouclier_dit(i));
        plan_boite(p, g, 0.80f, d, 0.91f, plan_ton(p, T_ROUGE, 0.25f)), plan_boite(p, g, 0.80f, g + (d - g) * i->bouclier, 0.91f, q);
        return;
    }
    const char *mot = i->verrou ? i->ferme ? "CLOSED" : i->bombe ? "BOMB" : i->cachee ? "HIDDEN" : i->seul ? "AUTO" : "LOCK"
                      : i->cherche ? "SEARCH" : i->ralenti == 2 ? "SLOW" : i->surchauffe ? "HOT" : i->libre ? "FREE" : "ROUTE";
    const uint32_t ton = !strcmp(mot, "HOT") ? T_ROUGE : i->verrou ? ton_cible(i) : i->cherche ? T_PALE : i->ralenti == 2 ? T_BLEU : T_VERT;
    plan_texte(p, l / 2, strlen(mot) > 5 ? 0.14f : 0.11f, strlen(mot) > 5 ? 0.25f : 0.30f, 0, plan_ton(p, ton, i->cherche && !i->verrou ? 0.5f + 0.5f * battement(i->t, 2) : i->seul ? 0.7f : 1), mot);
    if (i->verrou) {
        char s[8];
        nombre_court(s, i->dist);
        plan_texte(p, l / 2, 0.51f, 0.22f, 0, plan_ton(p, T_PALE, 1), s);
    } else {   // trois voyants : le laser, la charge, la propulsion
        const uint32_t voyants[3] = {i->laser == 2 ? T_BLEU : T_VERT, i->charge >= CHARGE_PRETE ? T_PALE : T_VERT, i->surchauffe ? T_ROUGE : i->pousse ? T_ORANGE : T_VERT};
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
    plan_boite(p, 0, 0, l, 1, plan_ton(p, T_FOND, 0.12f));   // à peine : on voit les ennemis à travers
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
        const char *mot = i->ferme ? "CLOSED" : i->cachee ? "HIDDEN" : i->bombe ? "BOMB" : i->atteint ? "IN RANGE" : i->a_portee > 1 ? "FAR" : i->seul ? "AUTO" : "AIM";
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

// Le cockpit est un modèle à part, posé autour de la caméra : il tourne avec le vaisseau, et la caméra à peine après lui. Ici, son
// repère : l'avant est -x, la droite +y, le haut +z (coins lus dans le modèle, œil et place dans le jeu).
typedef struct {
    Q4 q;           // de sa rotation à celle de la caméra
    float champ;    // de la caméra, de haut en bas, en degrés
    V3 pivot;       // ce dont il est décalé ; (1, 0, 0) dans le jeu
    int corps;      // l'intérieur des cinématiques, qui fait partie du vaisseau, à la place de celui du jeu
    V3 ecart;       // lui est dans le décor : de combien une secousse y déplace l'œil
} Vue;
static const Vue kVueDuJeu = {{0, 0, 0, 1}, 45, {1, 0, 0}, 0, {0, 0, 0}};
static const struct { V3 coin[4]; float l; } kEcrans[2][3] = {{   // haut gauche, haut droit, bas droit, bas gauche, vus de l'œil ; largeur / hauteur
    {{{-3.80563f, -5.73240f, 14.88584f}, {-5.49751f, -4.45733f, 14.88584f}, {-5.21185f, -4.07822f, 13.99864f}, {-3.51996f, -5.35330f, 13.99864f}}, 2.1055f},
    {{{-7.4463f, -0.6430f, 14.3680f}, {-7.4463f, 0.6430f, 14.3680f}, {-7.0508f, 0.6430f, 13.7125f}, {-7.0508f, -0.6430f, 13.7125f}}, 1.680f},
    {{{-5.49751f, 4.45730f, 14.88584f}, {-3.80563f, 5.73213f, 14.88584f}, {-3.51996f, 5.35328f, 13.99864f}, {-5.21185f, 4.07820f, 13.99864f}}, 2.1055f},
}, {
    {{{-3.80563f, -5.73240f, 13.087f}, {-5.49751f, -4.45733f, 13.087f}, {-5.21185f, -4.07822f, 12.199f}, {-3.51996f, -5.35330f, 12.199f}}, 2.1055f},
    {{{-7.4463f, -0.6430f, 13.630f}, {-7.4463f, 0.6430f, 13.630f}, {-7.0508f, 0.6430f, 12.990f}, {-7.0508f, -0.6430f, 12.990f}}, 1.680f},
    {{{-5.49751f, 4.45730f, 13.087f}, {-3.80563f, 5.73213f, 13.087f}, {-3.51996f, 5.35328f, 12.199f}, {-5.21185f, 4.07820f, 12.199f}}, 2.1055f},
}};
static V3 oeil(const Vue *v) {
    const V3 e = v3(4.138206f - v->pivot.x, -v->pivot.y, 17.5805998f - v->pivot.z);
    return v->corps ? plus(e, v->ecart) : e;
}
// Un point du cockpit, en pixels ; 0 : trop près de l'œil, ou derrière
static int vers_image(const SarHudCanvas *c, const Vue *v, V3 m, float *s) {
    const V3 d = q_tourner(v->q, moins(m, oeil(v)));
    const float loin = -d.x, k = c->height / 2 / (tanf(v->champ / DEG / 2) * loin);
    if (!(loin > 0.5f)) return 0;
    s[0] = c->width / 2 + d.y * k, s[1] = c->height / 2 - d.z * k;
    return 1;
}
// La part d'un écran, de (u0, v0) à (u1, v1), de 0 à 1
static int poser_part(Plan *p, const SarHudCanvas *c, const Vue *v, int e, float u0, float v0, float u1, float v1, float alpha) {
    const V3 *k = kEcrans[v->corps][e].coin, x = moins(k[1], k[0]), y = moins(k[3], k[0]);
    const float uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    float q[8];
    for (int i = 0; i < 4; i++)
        if (!vers_image(c, v, plus(k[0], plus(fois(x, uv[i][0]), fois(y, uv[i][1]))), q + 2 * i)) return 0;
    return plan_poser(p, c, q, kEcrans[v->corps][e].l * (u1 - u0) / (v1 - v0), alpha);
}
// Le bas et le bord des écrans de côté sont hors de l'image, plus ou moins d'après sa forme : la plus grande part qui reste
// visible quand le vaisseau vole droit. U : largeur, depuis le bord près du pilote ; V : hauteur, depuis le haut.
static void part_visible(const SarHudCanvas *c, const Vue *v, int e, float *U, float *V) {
    const V3 *k = kEcrans[v->corps][e].coin, x = moins(k[1], k[0]), y = moins(k[3], k[0]);
    const Vue droit = {{0, 0, 0, 1}, 45, v->pivot, v->corps, {0, 0, 0}};
    float mieux = 0;
    *U = *V = 0;
    for (int j = 20; j > 5; j--)
        for (int i = 20; i > 7; i--) {
            const float a = (float)i / 20, b = (float)j / 20;
            float bas[2], bord[2];   // le coin d'en bas et celui d'en haut du côté qui sort ; les deux autres sont plus haut
            const float u = e ? a : 1 - a;
            if (!vers_image(c, &droit, plus(k[0], plus(fois(x, u), fois(y, b))), bas) || !vers_image(c, &droit, plus(k[0], fois(x, u)), bord)) continue;
            const float w = fmaxf(fabsf(bas[0] - c->width / 2), fabsf(bord[0] - c->width / 2));
            const float note = a * b * b;
            if (w < c->width * 0.499f && bas[1] < c->height * 0.998f && note > mieux) mieux = note, *U = a, *V = b;
        }
}
// Le bas du viseur, en demi-hauteurs depuis le milieu : au-dessus des voyants des bombes, plus ou moins haut d'après le tableau de
// bord, quand le vaisseau vole droit. Son texte s'y mêlerait.
static float bas_du_viseur(const Vue *v) {
    const Vue droit = {{0, 0, 0, 1}, 45, v->pivot, v->corps, {0, 0, 0}};
    const V3 e = oeil(&droit), voyants = v3(-6.7f, 3.08f, v->corps ? 14.49f : 15.23f);
    return borne((voyants.z - e.z) / ((e.x - voyants.x) * tanf(22.5f / DEG)) + 0.012f, -0.34f, -0.05f);
}
// ecrans : combien les écrans se voient, de 0 à 1 (celui du milieu s'efface en plus sous un message : milieu) ; verre : le viseur
static void tableau_dessiner(const SarHudCanvas *c, const Instruments *i, const Vue *v, float ecrans, float milieu, float verre) {
    Plan p;
    for (int e = 0; ecrans > 0 && e < 3; e++) {
        if (e == 1 && milieu <= 0) continue;
        if (!poser_part(&p, c, v, e, -0.012f, -0.02f, 1.012f, 1.02f, e == 1 ? ecrans * milieu : ecrans)) continue;
        plan_verre(&p, i->t);
        if (e == 1) {
            if (poser_part(&p, c, v, 1, 0, 0, 1, 1, ecrans * milieu)) ecran_milieu(&p, i);
            continue;
        }
        const float alerte = bouclier_bas(i) ? battement(i->t, 2) : 0;
        if (e == 0 && (alerte > 0 || i->touche > 0)) plan_boite(&p, 0, 0, p.l, 1, plan_ton(&p, T_ROUGE, fmaxf(0.10f * alerte, 0.22f * i->touche)));
        float U, V;
        part_visible(c, v, e, &U, &V);
        if (!(U > 0) || !poser_part(&p, c, v, e, e ? 0 : 1 - U, 0, e ? U : 1, V, ecrans)) continue;
        if (e) ecran_droit(&p, i);
        else ecran_gauche(&p, i);
    }
    // le viseur : un verre au-dessus du tableau, à droite du réticule, tourné un peu vers le pilote. Il bouge avec le cockpit.
    const float x0 = 0.54f, x1 = 0.96f, bas = bas_du_viseur(v), haut = bas + 0.50f, t = tanf(22.5f / DEG);   // en demi-hauteurs, depuis le milieu
    const float coins[4][2] = {{x0, haut - 0.02f}, {x1, haut}, {x1, bas}, {x0, bas + 0.02f}};
    float q[8];
    int bons = verre > 0;
    for (int k = 0; bons && k < 4; k++) bons = vers_image(c, v, plus(oeil(v), v3(-10, 10 * t * coins[k][0], 10 * t * coins[k][1])), q + 2 * k);
    if (bons && plan_poser(&p, c, q, 0.84f, 0.92f * verre)) viseur(&p, i);
}
#endif
