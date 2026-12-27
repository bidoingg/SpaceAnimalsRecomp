// essai_visee.c : visee.h seul, sans le jeu. Les véhicules y sont simulés d'après les équations lues dans les scripts.
//   gcc -std=c11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -o essai_visee essai_visee.c -lm && ./essai_visee
#include "../visee.h"

#include <stdio.h>
#include <stdlib.h>

static int g_faits, g_rates;
#define VOIR(ok, ...) do { g_faits++; if (!(ok)) { g_rates++; printf("RATÉ %s:%d : ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static float hasard(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
static Q4 q_vers(V3 d, float roulis) {   // le quaternion d'un tir vers d, tourné de ce roulis autour de lui
    d = unitaire(d);
    const V3 z = fabsf(d.z) > 0.99f ? v3(0, 1, 0) : v3(0, 0, 1);
    const V3 x = fois(d, -1), y = unitaire(vectoriel(z, x)), h = vectoriel(x, y);
    // matrice (x, y, h) en colonnes -> quaternion
    const float m00 = x.x, m10 = x.y, m20 = x.z, m01 = y.x, m11 = y.y, m21 = y.z, m02 = h.x, m12 = h.y, m22 = h.z, t = m00 + m11 + m22;
    Q4 q;
    if (t > 0) { const float s = sqrtf(t + 1) * 2; q = (Q4){(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s}; }
    else if (m00 > m11 && m00 > m22) { const float s = sqrtf(1 + m00 - m11 - m22) * 2; q = (Q4){0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s}; }
    else if (m11 > m22) { const float s = sqrtf(1 + m11 - m00 - m22) * 2; q = (Q4){(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s}; }
    else { const float s = sqrtf(1 + m22 - m00 - m11) * 2; q = (Q4){(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s}; }
    const float a = roulis / DEG * 0.5f;
    return q_fois((Q4){d.x * sinf(a), d.y * sinf(a), d.z * sinf(a), cosf(a)}, q);
}

static void essai_tirs(void) {
    float angle;
    for (int i = 0; i < 20000; i++) {
        const V3 d = v3(hasard(-1, 1), hasard(-1, 1), hasard(-1, 1));
        if (norme(d) < 0.1f) continue;
        Q4 q = q_vers(d, hasard(-180, 180));
        VOIR(ecart_angle(q_avant(q), d) < 0.1f, "le quaternion d'essai est faux : %f", ecart_angle(q_avant(q), d));
        const V3 de = v3(hasard(-1e4f, 1e4f), hasard(-700, 700), hasard(-700, 700));
        const V3 biais = fois(v3(hasard(-1, 1), hasard(-1, 1), hasard(-1, 1)), 0.4f), vers = plus(de, fois(unitaire(plus(unitaire(d), biais)), hasard(100, 9000)));
        const Q4 avant = q;
        const float a = ecart_angle(moins(vers, de), d);
        const int fait = flechir(&q, de, vers, 10, &angle);
        VOIR(fait == (a <= 10) || fabsf(a - 10) < 0.05f, "angle %f, fait %d", a, fait);
        if (!fait) VOIR(!memcmp(&q, &avant, sizeof q), "un tir laissé a changé");
        else {
            VOIR(ecart_angle(q_avant(q), moins(vers, de)) < 0.1f, "le tir part à %f degrés de la cible", ecart_angle(q_avant(q), moins(vers, de)));
            VOIR(fabsf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) < 1e-3f, "quaternion non unitaire");
            const V3 h0 = q_tourner(avant, v3(0, 0, 1)), h1 = q_tourner(q, v3(0, 0, 1));
            VOIR(ecart_angle(h0, h1) < a + 0.2f, "le roulis a tourné de %f pour un écart de %f", ecart_angle(h0, h1), a);
        }
    }
    Q4 droit = q_vers(v3(1, 0, 0), 0);   // tout droit, le cas de tous les jours
    VOIR(flechir(&droit, v3(0, 0, 0), v3(3000, 0, 0), 10, &angle) && angle < 0.05f && isfinite(droit.w), "tout droit");
    Q4 nul = {0, 0, 0, 0}, sale = {NAN, 0, 0, 1};
    VOIR(!flechir(&nul, v3(0, 0, 0), v3(3000, 0, 0), 180, &angle), "quaternion nul");
    VOIR(!flechir(&sale, v3(0, 0, 0), v3(3000, 0, 0), 180, &angle), "quaternion NaN");
    droit = q_vers(v3(1, 0, 0), 0);
    VOIR(!flechir(&droit, v3(0, 0, 0), v3(NAN, 0, 0), 180, &angle), "cible NaN");

    // une cible qui file : le tir doit tomber dessus
    for (int i = 0; i < 2000; i++) {
        const V3 p = v3(hasard(1000, 5000), hasard(-2000, 2000), hasard(-600, 600)), v = v3(hasard(-1500, 1500), hasard(-1500, 1500), hasard(-500, 500));
        const V3 ou = interception(v3(0, 0, 0), p, v, LASER_VITESSE, LASER_BOITE);
        const float t = fmaxf(0, norme(ou) - LASER_BOITE) / LASER_VITESSE;
        VOIR(norme(moins(ou, plus(p, fois(v, t)))) < 6, "le tir passe à %f", norme(moins(ou, plus(p, fois(v, t)))));
    }
}

static Candidat cible(int id, float lacet, float tangage, float dist) {
    const float l = lacet / DEG, t = tangage / DEG;
    return (Candidat){.cle = {0x10000ull + (uint64_t)id * 8, 1, -1}, .p = v3(dist * cosf(t) * cosf(l), dist * cosf(t) * sinf(l), dist * sinf(t)), .rayon = 80};
}
static void essai_verrou(void) {
    Axe a = {.o = v3(0, 0, 0), .d = v3(1, 0, 0), .portee = 9000, .rails = 1};
    Candidat c[8] = {cible(1, 20, 0, 3000), cible(2, 4, 1, 3000), cible(3, -9, 0, 2500), cible(4, -25, 5, 4000), cible(5, 170, 0, 1000)};
    Verrou v = {0};
    VOIR(verrou_avancer(&v, &a, c, 5, 0, 0, 0) == V_RIEN && !v.actif, "rien demandé");
    VOIR(verrou_avancer(&v, &a, c, 5, 1, 0, 0) == V_PRIS && v.cle.rec == c[1].cle.rec, "la plus proche du réticule");
    // à droite (sens 1) : la 3, puis la 4, puis retour par l'autre bord ; jamais celle de derrière
    const int suite[] = {3, 4, 1, 2, 3};
    for (int i = 0; i < 5; i++) {
        VOIR(verrou_avancer(&v, &a, c, 5, 1, 0, 1) == V_CHANGE && v.cle.rec == 0x10000ull + (uint64_t)suite[i] * 8, "à droite, étape %d : %llu", i, (unsigned long long)(v.cle.rec - 0x10000) / 8);
        VOIR(verrou_avancer(&v, &a, c, 5, 1, 0, 0) == V_RIEN, "elle reste");
    }
    VOIR(verrou_avancer(&v, &a, c, 5, 1, 0, -1) == V_CHANGE && v.cle.rec == c[1].cle.rec, "à gauche");
    // elle disparaît : gardée un instant, puis une autre
    Candidat reste[4] = {c[0], c[2], c[3], c[4]};
    int pas = 0, fait = 0;
    while (pas < 60 && !(fait = verrou_avancer(&v, &a, reste, 4, 1, 0, 0))) pas++;
    VOIR(fait == V_CHANGE && pas >= 6 && pas < 12 && v.cle.rec == c[2].cle.rec, "remplacée après %d étapes par %llu", pas, (unsigned long long)(v.cle.rec - 0x10000) / 8);
    pas = 0;
    while (pas < 60 && !(fait = verrou_avancer(&v, &a, NULL, 0, 1, 0, 0))) pas++;
    VOIR(fait == V_LACHE && !v.actif && pas < 40, "plus rien : lâchée après %d", pas);
    VOIR(verrou_avancer(&v, &a, NULL, 0, 1, 0, 0) == V_RIEN, "rien à prendre");
    // dépassée sur les rails : lâchée tout de suite ; en zone ouverte, gardée
    for (int rails = 0; rails < 2; rails++) {
        a.rails = rails;
        v = (Verrou){0};
        verrou_avancer(&v, &a, c + 1, 1, 1, 0, 0);
        Candidat derriere = c[1];
        derriere.p = v3(-500, 100, 0);
        fait = 0;
        for (pas = 0; pas < 60 && !fait; pas++) fait = verrou_avancer(&v, &a, &derriere, 1, 1, 0, 0);
        VOIR(rails ? fait == V_LACHE && pas <= 2 : !fait && v.actif, "derrière, rails %d : %d après %d", rails, fait, pas);
    }
    // les parties d'un même ennemi : celle qui se referme laisse la place à une ouverte, sinon elle reste, grise
    a.rails = 1;
    Candidat b[3] = {cible(9, 0, 0, 3000), cible(9, 5, 0, 3000), cible(9, -5, 0, 3000)};
    for (int i = 0; i < 3; i++) b[i].cle.partie = i, b[i].vie = 40;
    v = (Verrou){0};
    verrou_avancer(&v, &a, b, 3, 1, 0, 0);
    VOIR(v.cle.partie == 0 && v.vie == 40 && v.vie_max == 40, "partie 0, vie %d/%d", v.vie, v.vie_max);
    b[0].ferme = 1, b[0].malus = 1.5f, b[0].vie = 20;
    pas = 0, fait = 0;
    while (pas < 60 && !(fait = verrou_avancer(&v, &a, b, 3, 1, 0, 0))) pas++;
    VOIR(fait == V_CHANGE && v.cle.partie != 0 && pas >= 5 && pas < 12, "refermée : une autre après %d étapes", pas);
    // une ouverture qui clignote ne fait pas sauter le verrou
    b[0].ferme = 0, b[0].malus = 0;
    v = (Verrou){0};
    verrou_avancer(&v, &a, b, 3, 1, 0, 0);
    for (int i = 0; i < 200; i++) {
        b[0].ferme = i / 4 & 1, b[0].malus = b[0].ferme ? 1.5f : 0;
        VOIR(verrou_avancer(&v, &a, b, 3, 1, 0, 0) == V_RIEN && v.cle.partie == 0, "elle clignote : étape %d", i);
    }
    b[0].ferme = 1, b[0].malus = 1.5f;
    b[1].ferme = b[2].ferme = 1, b[1].malus = b[2].malus = 1.5f;
    const int p = v.cle.partie;
    for (int i = 0; i < 100; i++) VOIR(verrou_avancer(&v, &a, b, 3, 1, 0, 0) == V_RIEN && v.cle.partie == p && v.ferme, "toutes fermées : elle reste");
    // le mode automatique change d'avis, sans clignoter
    v = (Verrou){0};
    Candidat d[2] = {cible(1, 3, 0, 3000), cible(2, -3.5f, 0, 3000)};
    verrou_avancer(&v, &a, d, 2, 1, 1, 0);
    int changes = 0;
    for (int i = 0; i < 300; i++) {
        a.d = unitaire(v3(1, 0.02f * sinf((float)i * 0.2f), 0));
        changes += verrou_avancer(&v, &a, d, 2, 1, 1, 0) == V_CHANGE;
    }
    VOIR(changes <= 1, "deux voisines, le réticule tremble : %d changements", changes);
    a.d = unitaire(v3(1, -0.075f, 0));
    for (int i = 0; i < 30; i++) verrou_avancer(&v, &a, d, 2, 1, 1, 0);
    VOIR(v.cle.rec == d[1].cle.rec, "l'autre, une fois qu'on la vise");
    // les coups de stick passent par toutes les cibles, puis reviennent ; à gauche défait à droite
    a = (Axe){.o = v3(0, 0, 0), .d = v3(1, 0, 0), .portee = 9000, .laser = 5300, .rails = 1};
    for (int k = 0; k < 300; k++) {
        Candidat h[9];
        const int n = 2 + rand() % 8;
        for (int i = 0; i < n; i++) h[i] = cible(i, hasard(-40, 40), hasard(-15, 15), hasard(1000, 8500));
        v = (Verrou){0};
        if (verrou_avancer(&v, &a, h, n, 1, 0, 0) != V_PRIS) continue;
        const uint64_t premiere = v.cle.rec;
        int vues = 0, visibles = 0;
        for (int i = 0; i < n; i++) visibles |= (ecart_angle(h[i].p, a.d) < 44) << i;
        for (int i = 0; i < n; i++) verrou_avancer(&v, &a, h, n, 1, 0, 1), vues |= 1 << (v.cle.rec - 0x10000) / 8;
        VOIR((vues & visibles) == visibles, "toutes : %x sur %x", vues, visibles);
        while (v.cle.rec != premiere && n > 1) if (verrou_avancer(&v, &a, h, n, 1, 0, 1) != V_CHANGE) break;
        VOIR(v.cle.rec == premiere, "on revient à la première");
        if (verrou_avancer(&v, &a, h, n, 1, 0, 1) == V_CHANGE) verrou_avancer(&v, &a, h, n, 1, 0, -1);
        VOIR(v.cle.rec == premiere, "droite puis gauche");
    }
    // des vaisseaux à ailes, souvent l'un au-dessus de l'autre : elles ne sont dans la liste que pour celui qui est verrouillé. De
    // chacun, un coup de chaque côté mène à ses ailes ; et en allant toujours du même côté, tous passent
    for (int k = 0; k < 400; k++) {
        V3 p[5];
        float cap[5];
        const int n = 1 + rand() % 5, sens = k & 1 ? 1 : -1;
        for (int i = 0; i < n; i++) p[i] = fois(unitaire(v3(1, tanf(hasard(-3, 3) * (float)(i % 3) / DEG), tanf(hasard(-15, 15) / DEG))), hasard(1500, 8000)), cap[i] = hasard(-60, 60) / DEG;
#define VAISSEAUX(h, m) do { \
        m = 0; \
        for (int i = 0; i < n; i++) { \
            h[m] = (Candidat){.cle = {0x10000u + 8u * (uint64_t)i, 1, -1}, .p = p[i], .rayon = 70, .vie = 100}, m++; \
            for (int j = 0; j < 2 && v.actif && v.cle.rec == 0x10000u + 8u * (uint64_t)i; j++) \
                h[m] = h[m - 1 - j], h[m].cle.partie = h[m].boite = ZONE + j, h[m].malus = 0.15f, h[m].p = plus(p[i], v3(36 * sinf(cap[i]) * (float)(2 * j - 1), -36 * cosf(cap[i]) * (float)(2 * j - 1), 0)), m++; \
        } \
    } while (0)
        Candidat h[8];
        int m, vus = 0;
        v = (Verrou){0};
        VAISSEAUX(h, m);
        VOIR(verrou_avancer(&v, &a, h, m, 1, 0, 0) == V_PRIS && v.cle.partie == -1, "un vaisseau, en entier d'abord");
        for (int i = 0; i < 3 * n + 1; i++) {
            const uint64_t lui = v.cle.rec;
            vus |= 1 << (lui - 0x10000) / 8;
            if (v.cle.partie == -1) {
                Verrou w = v;
                VAISSEAUX(h, m);
                VOIR(verrou_avancer(&w, &a, h, m, 1, 0, sens) == V_CHANGE && w.cle.rec == lui && w.cle.partie == (sens > 0 ? ZONE + 1 : ZONE), "de ce côté, son aile : %d", w.cle.partie);
                w = v;
                VOIR(verrou_avancer(&w, &a, h, m, 1, 0, -sens) == V_CHANGE && w.cle.rec == lui && w.cle.partie == (sens > 0 ? ZONE : ZONE + 1), "de l'autre, l'autre : %d", w.cle.partie);
            }
            VAISSEAUX(h, m);
            verrou_avancer(&v, &a, h, m, 1, 0, sens);
        }
        VOIR(vus == (1 << n) - 1, "tous les vaisseaux : %x sur %d", vus, n);
    }
#undef VAISSEAUX
    // un astéroïde : à la demande et en plein dans le réticule ; jamais de lui-même, ni avant un ennemi
    {
        Candidat r[2] = {cible(1, 3, 0, 2500), cible(2, -18, 0, 3000)};
        r[0].malus = 0.6f;
        v = (Verrou){0};
        VOIR(verrou_avancer(&v, &a, r, 2, 1, 0, 0) == V_PRIS && v.cle.rec == r[1].cle.rec, "l'ennemi avant la roche");
        v = (Verrou){0};
        VOIR(verrou_avancer(&v, &a, r, 1, 1, 0, 0) == V_PRIS, "la roche, faute de mieux");
        v = (Verrou){0};
        VOIR(verrou_avancer(&v, &a, r, 1, 1, 1, 0) == V_RIEN, "jamais d'elle-même");
        v = (Verrou){0};
        for (int i = 0; i < 60; i++) verrou_avancer(&v, &a, NULL, 0, 1, 0, 0);
        VOIR(verrou_avancer(&v, &a, r, 1, 1, 0, 0) == V_RIEN, "ni une fois l'appui passé");
        // hors de portée des lasers : une autre, à portée, passe avant ; et rien de loin sur le côté
        Candidat l[2] = {cible(1, 1, 0, 8000), cible(2, 5, 0, 4000)};
        v = (Verrou){0};
        VOIR(verrou_avancer(&v, &a, l, 2, 1, 0, 0) == V_PRIS && v.cle.rec == l[1].cle.rec, "celle qu'on peut toucher");
        l[0] = cible(1, 25, 0, 8000);
        v = (Verrou){0};
        VOIR(verrou_avancer(&v, &a, l, 1, 1, 0, 0) == V_RIEN, "loin et de côté : rien");
    }
    // un coup de stick juste après avoir abattu la cible : de l'autre côté tout de suite
    {
        Candidat t3[3] = {cible(1, 0, 0, 3000), cible(2, 9, 0, 3000), cible(3, -9, 0, 3000)};
        v = (Verrou){0};
        verrou_avancer(&v, &a, t3, 3, 1, 0, 0);
        a.morte = 1;
        verrou_avancer(&v, &a, t3 + 1, 2, 1, 0, 0);
        VOIR(verrou_avancer(&v, &a, t3 + 1, 2, 1, 0, 1) == V_CHANGE && v.cle.rec == t3[2].cle.rec, "à droite, la cible abattue");
        a.morte = 0;
    }
    // du hasard : jamais de plantage, jamais une cible hors de portée prise
    for (int k = 0; k < 20000; k++) {
        Candidat h[12];
        const int n = rand() % 13;
        for (int i = 0; i < n; i++) h[i] = cible(rand() % 9, hasard(-180, 180), hasard(-89, 89), hasard(10, 15000)), h[i].cle.partie = rand() % 3 - 1, h[i].ferme = rand() % 4 == 0;
        a.rails = rand() & 1, a.fige = rand() % 5 == 0;
        a.d = unitaire(v3(hasard(-1, 1), hasard(-1, 1), hasard(-0.5f, 0.5f)));
        fait = verrou_avancer(&v, &a, h, n, rand() % 20 != 0, rand() & 1, rand() % 3 - 1);
        VOIR((fait != V_PRIS && fait != V_CHANGE) || (v.actif && v.dist <= a.portee * 1.001f), "prise à %f", v.dist);
        VOIR(fini(v.p) && fini(v.v), "position infinie");
    }
}

// Les véhicules, une étape chacun (équations des scripts, notes « steering »)
typedef struct { int genre, libre; V3 pos; float t, l, rt, rl, taux, z, zad, y, yad, tour_l, tour_t, avance; } Nef;
static float cran(float v, float m) { return borne(v, -m, m); }
static void avancer(Nef *n, float X, float Y) {
    const float dt = ETAPE;
    if (n->genre == ARWING) {
        n->l += 30 * dt * cran(0.1f * (-0.68f * X - n->l), 2.3f), n->t += 30 * dt * cran(0.1f * (-0.68f * Y - n->t), 2.3f);
        if (n->libre) n->taux += 30 * dt * cran(0.1f * (1.35f * n->l - n->taux), 36), n->rl = replier(n->rl + n->taux * dt);
    } else if (n->genre == BLUE_MARINE) {
        n->z += 20 * dt * cran(0.7f * X - n->z, 10), n->zad += 20 * dt * cran(0.5f * (n->z - n->zad), 5), n->l += 20 * dt * cran(0.1f * (-n->zad - n->l), 3);
        n->y += 20 * dt * cran(0.7f * Y - n->y, 6), n->yad += 20 * dt * cran(0.1f * (-n->y - n->yad), 2.5f), n->t += 20 * dt * cran(0.2f * (0.98f * n->yad - n->t), 3);
    } else {
        const float mx = X / 60, my = Y / 60;
        n->l += 30 * dt * cran(0.1f * (-0.78f * X - n->l), 2.25f);
        n->tour_l += 30 * dt * cran(0.1f * (-15 * mx - n->tour_l), 10), n->tour_t += 30 * dt * cran(0.1f * (5 - 25 * my - n->tour_t), 5);
    }
    const float l = (n->rl + n->l) / DEG, t = (n->rt + n->t) / DEG;
    n->pos = plus(n->pos, fois(v3(cosf(t) * cosf(l), 1.4f * cosf(t) * sinf(l), n->genre == LANDMASTER ? 0 : 1.4f * sinf(t)), n->avance * dt));
    if (!n->libre) n->pos.y = cran(n->pos.y, 700), n->pos.z = cran(n->pos.z, 680);
}
static V3 ligne(const Nef *n) {
    const float l = (n->rl + n->l + (n->genre == LANDMASTER ? n->tour_l : 0)) / DEG, t = (n->genre == LANDMASTER ? n->tour_t : n->rt + n->t) / DEG;
    return v3(cosf(t) * cosf(l), cosf(t) * sinf(l), sinf(t));
}
static Vol vol(const Nef *n, float jx, float jy) {
    return (Vol){.genre = n->genre, .libre = n->libre, .pos = n->pos, .axe = ligne(n), .tangage = n->t, .lacet = n->l, .rail_tangage = n->rt, .rail_lacet = n->rl, .jx = jx, .jy = jy};
}
static void essai_suivi(void) {
    static const char *const noms[] = {"Arwing", "Landmaster", "Blue Marine"};
    for (int genre = 0; genre < 4; genre++) {   // 3 : l'Arwing en zone ouverte
        const int g = genre == 3 ? ARWING : genre;
        for (int cas = 0; cas < 9; cas++) {   // trois forces : 30, 60 (celle du départ) et 100 %
            const float ecart = cas % 2 ? 25.0f : 12.0f, dist = cas % 3 == 0 ? 3000 : cas % 3 == 1 ? 4500 : 7000, force = cas < 3 ? 0.6f : cas < 6 ? 1 : 0.3f;
            Nef n = {.genre = g, .libre = genre == 3, .avance = g == ARWING ? 1200 : g == LANDMASTER ? 425 : 400};
            V3 p = v3(dist * cosf(ecart / DEG), dist * sinf(ecart / DEG), dist * 0.06f), vit = v3(n.avance * 0.9f, cas & 1 ? 150 : 0, 0);
            Suivi s = {0};
            int vu = -1, tours = 0;
            float avant = 0, pire = 0, somme = 0;
            for (int k = 0; k < 240; k++) {
                float x = 0, y = 0;
                const Vol e = vol(&n, 0, 0);
                const float er = replier(lacet_de(moins(p, n.pos)) - lacet_de(ligne(&n))), a = ecart_angle(moins(p, n.pos), ligne(&n));
                if (vu < 0 && a < 2.5f) vu = k;
                if (vu >= 0 && k > vu + 30) pire = fmaxf(pire, a), somme += a;
                if (k > 20 && fabsf(er) > 0.4f) { if (er * avant < 0) tours++; avant = er; }
                if (!suivre(&s, &e, 1, p, force, &x, &y)) x = y = 0;
                VOIR(fabsf(x) <= 60 && fabsf(y) <= 60, "stick hors des bornes");
                avancer(&n, x, y);
                p = plus(p, fois(vit, ETAPE));
            }
            printf("  suivi %-11s%s force %3.0f %%, %2.0f degrés à %4.0f : dans 2,5 degrés après %d étapes, puis au pire %.1f, allers-retours %d\n", noms[g], genre == 3 ? " (libre)" : "", force * 100, ecart, dist, vu, pire, tours);
            if (force < 0.5f) continue;   // un suivi léger ne va ni si vite ni si loin, c'est voulu : les tirs font le reste
            VOIR(vu >= 0 && vu < (g == BLUE_MARINE ? 130 : 90), "trop lent : %d", vu);
            VOIR(tours <= 3, "il oscille : %d", tours);
            VOIR(pire < 6, "il décroche : %f", pire);
        }
        // le joueur tire à fond de l'autre côté : c'est lui qui conduit
        Nef n = {.genre = g, .libre = genre == 3, .avance = 400}, seul = n;
        Suivi s = {0};
        const V3 p = v3(4000, 800, 0);
        for (int k = 0; k < 60; k++) {
            float x = 60, y = 0;   // à droite toute ; la cible est à gauche
            const Vol e = vol(&n, 60, 0);
            suivre(&s, &e, 1, p, 1, &x, &y);
            avancer(&n, x, y), avancer(&seul, 60, 0);
        }
        VOIR(fabsf(n.l - seul.l) < 1, "%s : le joueur n'a plus la main (%f au lieu de %f)", noms[g], n.l, seul.l);
        // lâcher la cible rend le stick sans à-coup
        float dernier = 0, saut = 0;
        for (int k = 0; k < 60; k++) {
            float x = 0, y = 0;
            const Vol e = vol(&n, 0, 0);
            if (!suivre(&s, &e, k < 40, p, 1, &x, &y)) x = 0;
            if (k > 40) saut = fmaxf(saut, fabsf(x - dernier));
            dernier = x;
            avancer(&n, x, y);
        }
        VOIR(saut < 14 && dernier == 0, "%s : saut de %f en lâchant", noms[g], saut);
    }
    Suivi s = {0};
    Vol e = {.genre = ARWING};
    float x = 5, y = 6;
    for (int i = 0; i < 40; i++) VOIR(!suivre(&s, &e, 1, v3(3000, 500, 0), 0, &x, &y), "force 0 : jamais");
    for (int i = 0; i < 20000; i++) {   // du hasard, y compris une cible sur le vaisseau
        e = (Vol){.genre = rand() % 3, .libre = rand() & 1, .pos = v3(hasard(-100, 100), 0, 0), .axe = unitaire(v3(hasard(-1, 1), hasard(-1, 1), hasard(-1, 1))),
                  .tangage = hasard(-90, 90), .lacet = hasard(-360, 360), .rail_tangage = hasard(-90, 90), .rail_lacet = hasard(-720, 720), .jx = hasard(-60, 60), .jy = hasard(-60, 60)};
        const V3 p = i % 50 ? v3(hasard(-9000, 9000), hasard(-9000, 9000), hasard(-2000, 2000)) : e.pos;
        if (suivre(&s, &e, rand() % 10 != 0, p, hasard(0, 1), &x, &y)) VOIR(isfinite(x) && isfinite(y) && fabsf(x) <= 60 && fabsf(y) <= 60, "stick %f %f", x, y);
    }
}

// ---- l'aide : le joueur pousse, le vaisseau se pose
// Des joueurs, qui voient avec 180 ms de retard. 0 : il connaît l'angle à donner, sa main se trompe un peu. 1 : à fond vers elle,
// puis plus rien. 2 : il dose par crans. 3 : tout ou rien sur chaque axe, comme avec une croix.
enum { RETARD = 11 };
typedef struct { float ex[RETARD], ey[RETARD], gx[RETARD], gy[RETARD], x, y, bx, by; int k; } Joueur;
static void jouer(Joueur *h, int type, const Nef *n, V3 cible) {
    const V3 d = moins(cible, n->pos), a = ligne(n);
    const int i = h->k++ % RETARD;
    const float vx = h->ex[i], vy = h->ey[i], gx = h->gx[i], gy = h->gy[i], err = sqrtf(vx * vx + vy * vy);
    h->ex[i] = -replier(lacet_de(d) - lacet_de(a)), h->ey[i] = -(tangage_de(d) - tangage_de(a));
    h->gx[i] = -replier(lacet_de(d) - n->rl), h->gy[i] = -(tangage_de(d) - n->rt);
    if (h->k <= RETARD) return;
    float x, y;
    if (type == 0) {
        if (h->k % 20 == 0) h->bx = hasard(-0.12f, 0.12f), h->by = hasard(-0.12f, 0.12f);
        x = ((n->libre ? 0 : gx) + 1.2f * vx) / 41 + h->bx, y = (gy + 0.8f * vy) / 41 + h->by;
    } else if (type == 3) {
        x = fabsf(vx) > 3 ? copysignf(1, vx) : 0, y = fabsf(vy) > 3 ? copysignf(1, vy) : 0;
    } else {
        const float f = type == 1 ? (err > 3 ? 1 : 0) : err > 12 ? 1 : err > 5 ? 0.6f : err > 2 ? 0.3f : 0.15f;
        x = err > 0 ? vx / err * f : 0, y = err > 0 ? vy / err * f : 0;
    }
    const float m = fmaxf(1, sqrtf(x * x + y * y));
    h->x += 0.35f * (x / m - h->x), h->y += 0.35f * (y / m - h->y);   // le pouce
}
static Nef nef(int genre) {   // 3 : l'Arwing en zone ouverte
    const int g = genre == 3 ? ARWING : genre;
    return (Nef){.genre = g, .libre = genre == 3, .avance = g == ARWING ? 1200 : g == LANDMASTER ? 425 : 400};
}
static float lisse(int g) { return g == ARWING ? 0.2f : g == LANDMASTER ? 0.4f : 0.6f; }   // ce que le jeu fait du stick avant
static void essai_aide(void) {
    static const char *const noms[] = {"Arwing", "Landmaster", "Blue Marine", "Arwing (libre)"}, *const types[] = {"juste", "à fond ou rien", "par crans", "croix"};
    float x = 0, y = 0;
    // Du hasard, y compris une cible sur le vaisseau : jamais plus que ce qu'il pousse, jamais contre lui, rien au repos
    for (int i = 0; i < 3000; i++) {
        Aide s = {0};
        const float force = i % 10 ? hasard(0, 1) : 0;
        for (int k = 0; k < 20; k++) {
            const int repos = rand() % 5 == 0;
            const float m = repos ? 0 : hasard(0, 60), sens = hasard(-3.1416f, 3.1416f);
            const Vol e = {.genre = rand() % 3, .libre = rand() & 1, .pos = v3(hasard(-100, 100), 0, 0), .axe = unitaire(v3(hasard(-1, 1), hasard(-1, 1), hasard(-1, 1))),
                           .tangage = hasard(-90, 90), .lacet = hasard(-60, 60), .rail_tangage = hasard(-30, 30), .rail_lacet = hasard(-720, 720), .jx = m * cosf(sens), .jy = m * sinf(sens)};
            const V3 p = rand() % 50 ? v3(hasard(-9000, 9000), hasard(-9000, 9000), hasard(-2000, 2000)) : e.pos;
            x = e.jx, y = e.jy;
            const int aide = aider(&s, &e, rand() % 10 != 0, p, force, &x, &y);
            VOIR(isfinite(x) && isfinite(y) && fabsf(x) <= 60 && fabsf(y) <= 60, "stick %f %f", x, y);
            VOIR(aide || (x == e.jx && y == e.jy), "sans aide, le stick ne change pas");
            VOIR(!repos || !aide, "au repos : (%f, %f)", x, y);
            VOIR(force > 0 || !aide, "force 0 : jamais");
            VOIR(sqrtf((x - e.jx) * (x - e.jx) + (y - e.jy) * (y - e.jy)) <= m * fminf(1, 1.5f * force) + 0.01f, "elle ajoute plus qu'il ne pousse");
            VOIR(x * e.jx + y * e.jy >= -0.1f, "elle va contre lui : (%f, %f) pour (%f, %f)", x, y, e.jx, e.jy);
        }
    }
    for (int genre = 0; genre < 4; genre++) {
        const int g = genre == 3 ? ARWING : genre;
        const float haut = g == LANDMASTER ? 5 : 0;   // sa tourelle au repos regarde 5 degrés plus haut
        for (int cote = -1; cote <= 1; cote += 2) for (int cas = 0; cas < 5; cas++) {
            // 0 : poussé ailleurs. 1 : un peu trop vers elle, il s'y pose. 2 : à fond, il passe. 3 : elle est devant et il esquive à
            // fond. 4 : il lâche la cible en route.
            const float ou = cas == 3 ? 0 : 14.0f * (float)cote;
            Nef n = nef(genre), seul = n;
            Aide s = {0};
            V3 p = v3(4000 * cosf(ou / DEG), 4000 * sinf(ou / DEG), 4000 * tanf(haut / DEG));
            const float but = cas == 0 ? (float)cote : -(float)cote, m = cas == 1 ? (genre == 3 ? 0.2f : g == LANDMASTER ? 0.24f : 0.5f) : 1;
            float mx = 0, pres = 0, pres_seul = 0, saut = 0, dx = 0;
            for (int k = 0; k < 150; k++) {
                mx += lisse(g) * (but * m - mx);
                x = mx * 60, y = 0;
                const Vol e = vol(&n, x, y);
                const int aide = aider(&s, &e, cas != 4 || k < 20, p, 0.6f, &x, &y);
                if (cas == 0) VOIR(!aide, "%s, poussé ailleurs : (%f, %f) au lieu de %f", noms[genre], x, y, e.jx);
                if (cas == 4 && k >= 30) VOIR(!aide, "%s, lâché : encore (%f, %f)", noms[genre], x - e.jx, y);
                saut = fmaxf(saut, fabsf(x - e.jx - dx)), dx = x - e.jx;
                avancer(&n, x, y), avancer(&seul, e.jx, 0), p.x += n.avance * ETAPE;
                if (k == 90) pres = fabsf(replier(lacet_de(moins(p, n.pos)) - lacet_de(ligne(&n)))), pres_seul = fabsf(replier(lacet_de(moins(p, seul.pos)) - lacet_de(ligne(&seul))));
                if (cas == 3 && k == 24) VOIR(fabsf(n.pos.y) > 0.93f * fabsf(seul.pos.y), "%s, une esquive retenue : %.0f au lieu de %.0f", noms[genre], n.pos.y, seul.pos.y);
                if (cas == 2 && k == 110) VOIR(genre == 3 || fabsf(n.l - seul.l) < 4, "%s, poussé à fond, il ne passe pas : %.1f au lieu de %.1f", noms[genre], n.l, seul.l);
            }
            VOIR(saut <= 13, "%s, cas %d : un à-coup de %.1f", noms[genre], cas, saut);
            if (cas == 1) VOIR(pres < 2.5f && pres < 0.6f * pres_seul, "%s, il ne se pose pas : à %.1f degrés, sans aide %.1f", noms[genre], pres, pres_seul);
        }
        // Poussé à côté d'elle, à 60 ou 90 degrés de sa direction : rien. De près non plus, même droit vers elle
        for (int i = 0; i < 12; i++) {
            const Nef n = nef(genre);
            Aide s = {0};
            const float m = 12.0f * (float)(1 + i % 3), sens = (i / 3 % 2 ? 90 : 60) * (i / 6 ? 1.0f : -1.0f) / DEG;
            const V3 p = v3(4000, 0, 4000 * tanf((haut + 14) / DEG));
            for (int k = 0; k < 40; k++) {
                const Vol e = vol(&n, x = m * sinf(sens), y = -m * cosf(sens));
                VOIR(!aider(&s, &e, 1, p, 0.6f, &x, &y), "%s, poussé à côté d'elle (%d) : (%f, %f) au lieu de (%f, %f)", noms[genre], i, x, y, e.jx, e.jy);
            }
            s = (Aide){0};
            for (int k = 0; k < 40; k++) {
                const float loin = g == BLUE_MARINE ? 250 : 450;
                const Vol e = vol(&n, x = i % 2 ? 30 : -30, y = 0);
                VOIR(!aider(&s, &e, 1, v3(loin, (i % 2 ? -0.25f : 0.25f) * loin, 0), 0.6f, &x, &y), "%s, de près : %f au lieu de %f", noms[genre], x, e.jx);
            }
        }
        if (g == LANDMASTER) {   // la cible à la hauteur où la tourelle se tient au repos : rien à changer en hauteur
            Nef n = nef(genre);
            Aide s = {0};
            n.tour_t = 5;
            for (int k = 0; k < 40; k++) {
                const Vol e = vol(&n, x = -30, y = 0);
                aider(&s, &e, 1, v3(4000 * cosf(14 / DEG), 4000 * sinf(14 / DEG), 4000 * tanf(5 / DEG)), 0.6f, &x, &y);
                VOIR(x < -30 && fabsf(y) < 1, "%s, à sa hauteur : (%f, %f)", noms[genre], x, y);
            }
        }
        // Il s'en va d'elle : le vaisseau part comme sans aide. 0 : posé dessus d'une petite poussée, puis à fond vers le haut ;
        // 1 : de l'autre côté ; 2 : il allait vers elle, a lâché le stick, et elle vient devant lui ; 3 à 5 : elle est devant
        // lui, il pousse peu, de côté ; 6 : elle est à 45 degrés sur le côté, et il part en diagonale ; 7 : posé dessus en
        // poussant un peu trop, puis à fond du même côté.
        for (int cas = 0; cas < 8; cas++) {
            const float ou = cas < 3 || cas == 7 ? 14 : cas < 6 ? 0 : 45, peu = (const float[]){0.15f, 0.2f, 0.3f}[cas >= 3 && cas < 6 ? cas - 3 : 0], r = 0.7071f;
            const int avant = cas < 2 ? 180 : cas == 2 ? 38 : cas == 7 ? 120 : 0, duree = cas < 3 ? 15 : cas == 7 ? 40 : cas < 6 ? 120 : 60;
            const float px = cas == 0 ? 0 : cas == 1 || cas == 2 ? 1 : cas < 6 ? -peu : cas == 7 ? -1 : -r, py = cas == 0 ? -1 : cas == 6 ? -r : 0;
            V3 fait[2];
            for (int f = 0; f < 2; f++) {
                Nef n = nef(genre);
                Aide s = {0};
                V3 p = v3(4000 * cosf(ou / DEG), 4000 * sinf(ou / DEG), 4000 * tanf(haut / DEG)), de = n.pos;
                float mx = 0, my = 0, l = 0, t = 0;
                for (int k = 0; k < avant + duree; k++) {
                    const int va = k >= avant;
                    mx += lisse(g) * ((va ? px : cas == 2 ? (k < 8 ? -1 : 0) : cas == 7 ? (genre == 3 ? (k < 60 ? -0.21f : -0.084f) : g == LANDMASTER ? -0.4f : -0.5f) : k < 60 ? -0.21f : -0.084f) - mx), my += lisse(g) * ((va ? py : 0) - my);
                    if (k == avant) de = n.pos, l = n.l, t = n.t;
                    if (cas == 2 && k == avant) p = plus(n.pos, fois(vers(n.rl + n.l, n.rt + haut), 4000));
                    const Vol e = vol(&n, x = mx * 60, y = my * 60);
                    if (f || !va) aider(&s, &e, 1, p, 0.6f, &x, &y);   // sans aide : à partir du même endroit
                    avancer(&n, x, y), p.x += n.avance * ETAPE;
                }
                fait[f] = cas < 3 ? v3(0, n.l - l, n.t - t) : moins(n.pos, de);
            }
            const float seul = cas == 0 || cas == 6 ? fait[0].z : fait[0].y, aide = cas == 0 || cas == 6 ? fait[1].z : fait[1].y;
            VOIR((g == LANDMASTER && (cas == 0 || cas == 6)) || (genre == 3 && cas >= 3 && cas < 6) || aide / seul > (cas >= 3 && cas < 6 ? 0.75f : 0.88f), "%s, il s'en va d'elle (%d), et il est retenu : %.1f au lieu de %.1f", noms[genre], cas, aide, seul);
        }
        // Elle ondule presque devant lui, à quelques degrés : il corrige peu, d'un côté puis de l'autre, et l'aide reste
        float centre[2] = {0};
        for (int i = 0; i < 40; i++) for (int aide = 0; aide < 2; aide++) {
            srand((unsigned)(i * 7 + genre));
            Nef n = nef(genre);
            const float dist = hasard(2500, 6000), per = hasard(1.5f, 4), ph = hasard(0, 6), am = hasard(1, 4);
            Aide s = {0};
            Joueur h = {0};
            float mx = 0, my = 0;
            for (int k = 0; k < 240; k++) {
                const float w = am * sinf(6.28f * (float)k * ETAPE / per + ph), v = am * 0.5f * cosf(5 * (float)k * ETAPE / per + ph), avec = genre == 3 ? 0 : 1;
                const V3 p = v3(n.pos.x + dist * cosf(w / DEG), avec * n.pos.y + dist * sinf(w / DEG), avec * n.pos.z + dist * tanf((haut + v) / DEG));
                jouer(&h, 2, &n, p);
                mx += lisse(g) * (h.x - mx), my += lisse(g) * (h.y - my);
                x = mx * 60, y = my * 60;
                const Vol e = vol(&n, x, y);
                if (aide) aider(&s, &e, 1, p, 0.6f, &x, &y);
                avancer(&n, x, y);
                if (k >= 60) centre[aide] += ecart_angle(moins(p, n.pos), ligne(&n)) / (40 * 180);
            }
        }
        VOIR(centre[1] < 1 && centre[1] < 0.35f * centre[0], "%s, presque devant lui : à %.1f degrés, sans aide %.1f", noms[genre], centre[1], centre[0]);
        for (int type = 0; type < 4; type++) {
            float moy[2] = {0}, dedans[2] = {0}, total = 0;
            for (int i = 0; i < 80; i++) for (int aide = 0; aide < 2; aide++) {   // les mêmes combats, sans et avec
                srand((unsigned)(i * 7 + genre));
                Nef n = nef(genre);
                const float dist = hasard(2500, 6000), la = hasard(-22, 22), ta = hasard(-10, 14), per = hasard(1.5f, 4), ph = hasard(0, 6);
                V3 p = v3(dist * cosf(la / DEG), dist * sinf(la / DEG), dist * sinf(ta / DEG));
                if (g == LANDMASTER) p.z = fabsf(p.z) + 100;
                const V3 v = v3(n.avance, hasard(-250, 250), hasard(-80, 80));
                Aide s = {0};
                Joueur h = {0};
                float mx = 0, my = 0;
                for (int k = 0; k < 240; k++) {
                    jouer(&h, type, &n, p);
                    mx += lisse(g) * (h.x - mx), my += lisse(g) * (h.y - my);
                    x = mx * 60, y = my * 60;
                    const Vol e = vol(&n, x, y);
                    if (aide) aider(&s, &e, 1, p, 0.6f, &x, &y);
                    avancer(&n, x, y);
                    const float w = 250 * cosf(6.28f * (float)k * ETAPE / per + ph), a = ecart_angle(moins(p, n.pos), ligne(&n));
                    p = plus(p, fois(plus(v, v3(0, w, w * 0.3f)), ETAPE));
                    if (k >= 60) moy[aide] += a, dedans[aide] += a < 3, total += 0.5f;
                }
            }
            printf("  aide %-14s joueur %-14s : à %4.1f degrés de la cible (sans aide %4.1f), à moins de 3 degrés %3.0f %% du temps (%3.0f %%)\n", noms[genre], types[type],
                   moy[1] / total, moy[0] / total, 100 * dedans[1] / total, 100 * dedans[0] / total);
            VOIR(moy[1] < 0.8f * moy[0] && dedans[1] > dedans[0] + 0.1f * total, "%s, %s : l'aide n'aide pas", noms[genre], types[type]);
        }
    }
    srand(7);
}

// Le bouton relâché : quel que soit le cap, la correction s'efface sans que le vaisseau parte ailleurs
static void essai_lacher(void) {
    for (int k = 0; k < 48; k++) {
        const float cap = (float)(k % 8) * 45 - 180, cote = k % 3 == 0 ? 0 : k % 3 == 1 ? 700 : -400;   // droit devant, ou un peu de côté
        Nef n = {.genre = k % 6 >= 4 ? BLUE_MARINE : ARWING, .libre = k % 6 < 2, .rl = cap, .avance = k % 6 >= 4 ? 400 : 1200};
        const V3 devant = v3(cosf(cap / DEG), sinf(cap / DEG), 0), gauche = v3(-devant.y, devant.x, 0);
        Suivi s = {0};
        V3 p = plus(fois(devant, 3500), fois(gauche, cote));
        float x = 0, y = 0;
        for (int i = 0; i < 60; i++) {
            const Vol e = vol(&n, 0, 0);
            if (!suivre(&s, &e, 1, p, 0.6f, &x, &y)) x = y = 0;
            avancer(&n, x, y), p = plus(p, fois(devant, n.avance * ETAPE));
        }
        const float x0 = fabsf(x) + 0.01f, y0 = fabsf(y) + 0.01f;
        int reste = 0;
        for (int i = 0; i < 20; i++) {
            const Vol e = vol(&n, 0, 0);
            if (!suivre(&s, &e, 0, n.pos, 0.6f, &x, &y)) x = y = 0;
            else reste++;
            VOIR(fabsf(x) <= x0 && fabsf(y) <= y0, "cap %.0f, étape %d : stick (%.1f, %.1f) après (%.1f, %.1f)", cap, i, x, y, x0, y0);
            avancer(&n, x, y);
        }
        VOIR(reste < 10, "il s'efface en %d étapes", reste);
    }
}

// Le même combat, tourné d'un cap quelconque : les mêmes cibles, le même stick, les mêmes tirs
static V3 tourner(V3 v, float deg) {
    const float c = cosf(deg / DEG), s = sinf(deg / DEG);
    return v3(c * v.x - s * v.y, s * v.x + c * v.y, v.z);
}
static void essai_caps(void) {
    enum { ETAPES = 260, CAPS = 5 };
    static const float caps[CAPS] = {0, 90, 179.9f, -90, -135};
    for (int essai = 0; essai < 60; essai++) {
        const int genre = essai % 4 == 3 ? BLUE_MARINE : essai % 4 == 2 ? LANDMASTER : ARWING, libre = genre == ARWING && essai % 4 == 1;
        static float voulu[ETAPES][4];
        float depart[5][6];
        for (int i = 0; i < 5; i++) {
            const float loin = hasard(2000, 6000);
            depart[i][0] = loin, depart[i][1] = hasard(-0.5f, 0.5f) * loin, depart[i][2] = hasard(-0.15f, 0.15f) * loin;
            depart[i][3] = hasard(-600, 1200), depart[i][4] = hasard(-300, 300), depart[i][5] = hasard(-60, 60);
        }
        for (int k = 0; k < CAPS; k++) {
            Nef n = {.genre = genre, .libre = libre, .rl = caps[k], .avance = genre == ARWING ? 1200 : 400};
            Suivi s = {0};
            Ecart c = {0};
            Verrou v = {0};
            for (int i = 0; i < ETAPES; i++) {
                Candidat q[5];
                for (int j = 0; j < 5; j++) {
                    const float *d = depart[j], t = (float)i * ETAPE;
                    q[j] = (Candidat){.cle = {0x10000u + (uint64_t)j, 1, -1}, .p = tourner(v3(d[0] + d[3] * t, d[1] + d[4] * t, d[2] + d[5] * t), caps[k]), .rayon = 60, .vie = 1};
                }
                const Axe a = {.o = n.pos, .d = ligne(&n), .portee = 9000, .laser = 5000, .rails = !libre};
                const int demande = i % 130 < 100;   // tenu, relâché, repris
                verrou_avancer(&v, &a, q, 5, demande, 0, i % 50 == 40 ? 1 : 0);
                float x = 0, y = 0;
                const Vol e = vol(&n, 0, 0);
                const V3 ou = v.actif ? ecarter(&c, n.pos, a.d, interception(n.pos, v.p, v.v, LASER_VITESSE, LASER_BOITE), v.rayon, n.avance) : n.pos;
                if (!v.actif) c = (Ecart){0};
                if (!suivre(&s, &e, v.actif && !v.perdu, ou, 0.6f, &x, &y)) x = y = 0;
                const float dit[4] = {x, y, v.actif ? (float)(v.cle.rec & 7) : -1, v.angle};
                if (!k) memcpy(voulu[i], dit, sizeof dit);
                else VOIR(fabsf(dit[0] - voulu[i][0]) < 2.5f && fabsf(dit[1] - voulu[i][1]) < 2.5f && dit[2] == voulu[i][2],
                          "essai %d, genre %d%s, cap %.0f, étape %d : stick (%.1f, %.1f) cible %.0f au lieu de (%.1f, %.1f) %.0f", essai, genre, libre ? " libre" : "",
                          caps[k], i, dit[0], dit[1], dit[2], voulu[i][0], voulu[i][1], voulu[i][2]);
                n.pos = tourner(n.pos, -caps[k]);   // (le trajet, borné dans son propre repère)
                const float rl = n.rl;
                n.rl = replier(rl - caps[k]), avancer(&n, x, y), n.rl = replier(n.rl + caps[k]);
                n.pos = tourner(n.pos, caps[k]);
            }
        }
    }
}

// Ce qui vient droit sur le vaisseau : il passe à côté, sans quitter une cible qui garde ses distances
static void essai_ecart(void) {
    for (int k = 0; k < 60; k++) {
        const float vite = k % 3 == 0 ? 0 : k % 3 == 1 ? -600 : -1500;
        Nef n = {.genre = k % 5 == 4 ? BLUE_MARINE : ARWING, .avance = k % 5 == 4 ? 400 : 1200};
        V3 p = v3(6000, hasard(-400, 400), hasard(-300, 300));
        Suivi s = {0};
        Ecart c = {0};
        float pres = 1e9f, saut = 0, ax = 0, ay = 0;
        for (int i = 0; i < 1500 && p.x > n.pos.x - 300; i++) {
            float x = 0, y = 0;
            const Vol e = vol(&n, 0, 0);
            const V3 ou = ecarter(&c, n.pos, ligne(&n), p, 60, n.avance);
            if (!suivre(&s, &e, 1, ou, 0.6f, &x, &y)) x = y = 0;
            saut = fmaxf(saut, fmaxf(fabsf(x - ax), fabsf(y - ay))), ax = x, ay = y;
            avancer(&n, x, y);
            p = plus(p, v3(vite * ETAPE, 0, 0));
            pres = fminf(pres, norme(moins(p, n.pos)));
        }
        VOIR(pres > 110, "essai %d : il passe à %.0f", k, pres);
        VOIR(saut < 25, "essai %d : le stick saute de %.0f", k, saut);
    }
    Ecart c = {0};
    for (int i = 0; i < 300; i++) {   // une cible que l'on poursuit : visée en plein
        const V3 moi = v3(20.0f * (float)i, 0, 0), p = v3(20.0f * (float)i + 1500, 100, 50);
        VOIR(norme(moins(ecarter(&c, moi, v3(1, 0, 0), p, 60, 1200), p)) < 0.01f, "poursuite : écart à l'étape %d", i);
    }
    c = (Ecart){0};
    for (int i = 0; i < 20000; i++) VOIR(fini(ecarter(&c, v3(hasard(-90, 90), 0, 0), unitaire(v3(hasard(-1, 1), hasard(-1, 1), 0)), i % 40 ? v3(hasard(-400, 400), hasard(-90, 90), 0) : v3(0, 0, 0), 60, 1200)), "écart infini");
}

static void essai_ralenti(void) {
    const ReglageRalenti k = {0.45f, 4, 20};
    Ralenti r = {.f = 1, .reserve = 1};
    const float dt = 1 / 165.0f;
    VOIR(ralenti_avancer(&r, &k, dt, 1, D_ENTRER, 0) == 1, "il commence");
    float avant = r.f, pas = 0, t = 0;
    while (r.f > 0.4501f && t < 2) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0), pas = fmaxf(pas, avant / r.f), avant = r.f, t += dt;
    VOIR(t > 0.15f && t < 0.5f && pas < 1.10f, "descente en %f s, pas %f", t, pas);
    int fin = 0;
    while (!fin && t < 10) fin = ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0), t += dt;
    VOIR(fin == -1 && fabsf(t - 4) < 0.1f, "la réserve dure %f s", t);
    VOIR(ralenti_avancer(&r, &k, dt, 1, D_ENTRER, 0) == 0 && !r.actif, "vide : refusé");
    for (int i = 0; i < 165; i++) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0);
    VOIR(r.f == 1, "revenu à la vitesse normale : %f", r.f);
    const float vide = r.reserve;
    for (int i = 0; i < 165 * 5; i++) ralenti_avancer(&r, &k, dt, 0, D_RIEN, 0);
    VOIR(r.reserve == vide, "en pause, elle ne se remplit pas");
    for (int i = 0; i < 165 * 21; i++) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0);
    VOIR(r.reserve > 0.99f, "pleine après 21 s : %f", r.reserve);
    ralenti_avancer(&r, &k, dt, 1, D_ENTRER, 0);
    for (int i = 0; i < 100; i++) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0);
    VOIR(ralenti_avancer(&r, &k, dt, 0, D_RIEN, 0) == -1 && r.f == 1, "pause ou menu : 1 tout de suite, %f", r.f);
    const ReglageRalenti sans = {0.2f, 0, 20};
    r = (Ralenti){.f = 1, .reserve = 0};
    ralenti_avancer(&r, &sans, dt, 1, D_ENTRER, 0);
    for (int i = 0; i < 165 * 60; i++) ralenti_avancer(&r, &sans, dt, 1, D_RIEN, 0);
    VOIR(r.actif && r.f == 0.2f, "sans fin : %d %f", r.actif, r.f);
    // abattre sans arrêt ne rend pas le ralenti sans fin, et ce qui est gagné n'est pas perdu
    r = (Ralenti){.f = 1, .reserve = 1};
    ralenti_avancer(&r, &k, dt, 1, D_ENTRER, 0);
    t = 0;
    while (r.actif && t < 60) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0.02f), t += dt;
    VOIR(t > 6 && t < 9, "en abattant tout, 4 s en durent %f", t);
    for (int i = 0; i < 165; i++) ralenti_avancer(&r, &k, dt, 1, D_RIEN, 0);
    VOIR(r.reserve > 0.3f, "le reste est versé après : %f", r.reserve);
    for (int i = 0; i < 50000; i++) {
        const ReglageRalenti h = {hasard(-1, 2), (float)(rand() % 5), hasard(1, 40)};
        ralenti_avancer(&r, &h, hasard(-0.1f, 3), rand() % 8 != 0, rand() % 3, hasard(0, 0.3f));
        VOIR(r.f >= 0.0999f && r.f <= 1 && r.reserve >= 0 && r.reserve <= 1, "f %f, réserve %f", r.f, r.reserve);
    }
}

static void essai_suite(void) {
    // un point qui traverse l'écran, des étapes toutes les 37 ms (ralenti à 45 %) : montré sans recul ni saut
    Suite s = {0};
    uint64_t t = 1000000000, pas = 37000000, suivante = t;
    float x = 0.1f, avant = -1, saut = 0, recul = 0;
    for (int i = 0; i < 400; i++, t += 6060606) {   // 165 images par seconde
        while (suivante <= t) {
            const Endroit e = {.x = x, .y = 0.5f, .dedans = 1, .qui = 3};
            suite_ajouter(&s, suivante + (uint64_t)(rand() % 2000000), &e);
            x += 0.004f, suivante += pas;
        }
        const Endroit e = suite_lire(&s, t);
        if (i > 20) saut = fmaxf(saut, e.x - avant), recul = fmaxf(recul, avant - e.x);
        avant = e.x;
    }
    VOIR(saut < 0.0016f && recul < 0.0003f, "saut %f, recul %f (le pas moyen est %f)", saut, recul, 0.004f * 6.06f / 37);
}

// Un bloc qui bouge et tourne n'importe comment : la réponse exacte est comparée à 400 instants du trajet
static void essai_blocs(void) {
    const Q4 droit = {0, 0, 0, 1};
    const Bloc poutre = {.p = v3(0, 0, 0), .demi = v3(50, 1500, 50), .q = droit}, loin = {.p = v3(700, 190, 0), .demi = v3(60, 60, 60), .q = droit}, pres = {.p = v3(700, 130, 0), .demi = v3(60, 60, 60), .q = droit};
    VOIR(heurte(&poutre, v3(-140, 1000, 0), v3(760, 1500, 0), 1.1f) == 0, "le long d'une poutre, vers elle");
    VOIR(heurte(&poutre, v3(-140, 1000, 0), v3(-1000, 1500, 0), 1.1f) == 2, "le long d'une poutre, on s'en éloigne");
    VOIR(heurte(&loin, v3(0, 0, 0), v3(1320, 0, 0), 1.1f) == 2, "à 130 de la ligne : libre");
    VOIR(heurte(&pres, v3(0, 0, 0), v3(1320, 0, 0), 1.1f) <= 1, "à 70 de la ligne : non");
    int oui = 0;
    for (int i = 0; i < 20000; i++) {
        Bloc b = {.p = v3(hasard(-1500, 1500), hasard(-600, 600), hasard(-600, 600)), .demi = v3(hasard(5, 400), hasard(5, 400), hasard(5, 400)),
                  .v = v3(hasard(-600, 600), hasard(-600, 600), hasard(-600, 600)), .q = {hasard(-1, 1), hasard(-1, 1), hasard(-1, 1), hasard(-1, 1)}};
        const float n = sqrtf(b.q.x * b.q.x + b.q.y * b.q.y + b.q.z * b.q.z + b.q.w * b.q.w);
        if (n < 0.1f) continue;
        b.q = (Q4){b.q.x / n, b.q.y / n, b.q.z / n, b.q.w / n};
        if (i % 4 == 0) b.rond = 1, b.demi.y = b.demi.z = b.demi.x;
        const V3 a = v3(hasard(300, 2200), hasard(-500, 500), hasard(-500, 500));
        const float t = heurte(&b, v3(0, 0, 0), a, 1.1f);
        const Q4 inverse = {-b.q.x, -b.q.y, -b.q.z, b.q.w};
        float vu = 2, frole = 2;   // le premier instant où il est dedans ; dedans à dix unités près
        int debut = 0;
        for (int k = 0; k <= 400; k++) {
            const float u = (float)k / 400;
            const V3 l = q_tourner(inverse, moins(fois(a, u), plus(b.p, fois(b.v, 1.1f * u))));
            const float d = b.rond ? norme(l) - b.demi.x - LARGEUR : fmaxf(fabsf(l.x) - b.demi.x, fmaxf(fabsf(l.y) - b.demi.y, fabsf(l.z) - b.demi.z)) - LARGEUR;
            if (d < 0 && !k) debut = 1;
            if (d < 0 && vu > 1) vu = u;
            if (d < 12 && frole > 1) frole = u;
        }
        if (debut) continue;   // déjà contre lui : essayé plus bas
        VOIR(vu > 1 || fabsf(t - vu) < 0.004f, "bloc touché à %f, rendu %f", vu, t);
        VOIR(t > 1 || frole <= 1, "bloc jamais approché, rendu %f", t);
        oui += t <= 1;
    }
    VOIR(oui > 2000, "%d touchés", oui);
    const Bloc c = {.p = v3(100, 0, 0), .demi = v3(50, 50, 50), .q = {0, 0, 0, 1}};
    VOIR(heurte(&c, v3(0, 0, 0), v3(1000, 0, 0), 1) == 0, "contre lui, vers lui");
    VOIR(heurte(&c, v3(0, 0, 0), v3(-1000, 0, 0), 1) == 2, "contre lui, on s'éloigne");
    for (int i = 0; i < 1000; i++) {
        const float l = hasard(-179, 179), h = hasard(-80, 80);
        const V3 d = vers(l, h);
        VOIR(fabsf(norme(d) - 1) < 1e-4f && fabsf(replier(lacet_de(d) - l)) < 0.05f && fabsf(tangage_de(d) - h) < 0.05f, "direction (%f, %f)", l, h);
    }
}

int main(void) {
    srand(7);
    essai_blocs();
    essai_tirs();
    essai_verrou();
    essai_suivi();
    essai_aide();
    essai_lacher();
    essai_caps();
    essai_ecart();
    essai_ralenti();
    essai_suite();
    printf("visee.h : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
