// prises.h : les prises de vue du film d'un ennemi abattu (film.h), sans rien du jeu : des nombres en entrée, un cadre en sortie.
//
//   - PRISE_SUIVRE : la caméra part derrière le vaisseau, rattrape le tir et le suit jusqu'à l'ennemi ;
//   - PRISE_CIBLE : elle attend près de l'ennemi, tournée vers le vaisseau : les tirs arrivent sur elle ;
//   - PRISE_EPAVE : l'ennemi vient d'être touché à mort, elle est déjà à côté.
// Les trois finissent de même : elle tourne lentement autour de l'ennemi et s'en approche, au plus lent du ralenti.
//
// Tout est fonction du temps du film et de la place de l'ennemi : rien n'est retenu d'une étape à l'autre, sauf cette place lissée
// (l'ancre), que l'appelant tient à jour. Le jeu ne fait que 6 à 30 étapes par seconde pendant un film, et l'image glisse en ligne
// droite de l'une à l'autre : aucun mouvement brusque, il se verrait en escalier.
#ifndef PRISES_H
#define PRISES_H
#include "visee.h"

enum { PRISE_SUIVRE, PRISE_CIBLE, PRISE_EPAVE };
typedef struct {
    int genre;
    V3 depart;       // d'où part le tir
    V3 ecart;        // de là à l'ennemi, quand la prise est choisie ; si elle suit le tir, à l'impact. Ne change plus : lancé, un ennemi abattu
                     // passe à côté du vaisseau qui attend, et la caméra ferait le tour avec lui
    float rayon;     // la taille de l'ennemi, de son milieu à son bord
    float cote;      // -1 : la caméra est à gauche, 1 : à droite
    float theta;     // de combien elle est tournée autour de l'ennemi, en degrés : 0, du côté du vaisseau ; 180, derrière lui
    float phi;       // et au-dessus
} Prise;
typedef struct {
    float t;         // secondes depuis le début
    float impact;    // depuis que l'ennemi est touché à mort ; négatif : pas encore
    float parcouru;  // par le tir, qui continue tout droit après l'impact
    V3 cible;        // l'ennemi
    V3 ancre;        // le même, lissé : la caméra se place d'après lui, et regarde l'ennemi lui-même
    V3 tir;          // l'arrière du trait lumineux
} Moment;
typedef struct { V3 p, vise; float roulis, champ; } Cadre;   // degrés ; champ : de haut en bas

static float melanger(float a, float b, float k) { return a + (b - a) * k; }
static _Atomic int g_prise_recul = 100;   // (essais) de plus loin ou de plus près, en centièmes
static float recul_prise(float rayon) { return borne(7.5f * rayon, 360, 1600) * (float)g_prise_recul / 100; }   // d'où l'ennemi remplit la moitié de la hauteur
static V3 tourner_z(V3 v, float degres) {
    const float c = cosf(degres / DEG), s = sinf(degres / DEG);
    return v3(v.x * c - v.y * s, v.x * s + v.y * c, v.z);
}
// Un tour qui part doucement : l'angle après `t` secondes, vers une vitesse de `v` degrés par seconde
static float tour_doux(float t, float v, float elan) { return t <= 0 ? 0 : v * (t - elan * (1 - expf(-t / elan))); }
static V3 a_droite(V3 a) {   // horizontal, à droite de cette direction
    const V3 d = vectoriel(a, v3(0, 0, 1));
    return norme(d) > 0.05f ? unitaire(d) : v3(0, -1, 0);
}

static Cadre prise_cadre(const Prise *p, const Moment *m) {
    Cadre c;
    const float recul = recul_prise(p->rayon), ti = m->impact > 0 ? m->impact : 0;
    const float serre = 1 - 0.24f * (1 - expf(-ti / 0.8f)), coup = 3 * (1 - expf(-ti / 0.25f));   // elle s'approche ; le champ se resserre d'un coup
    if (p->genre == PRISE_SUIVRE) {
        const V3 e = m->impact < 0 ? moins(m->ancre, p->depart) : p->ecart, a = unitaire(e), droite = a_droite(a), haut = vectoriel(droite, a);
        // Derrière le tir, de loin d'abord (le vaisseau est dans l'image), et arrêtée en douceur avant l'ennemi
        const float x = m->parcouru - melanger(540, 260, marche(0, 1500, m->parcouru)), fin = norme(e) - recul, mou = 230;
        const float u = (fin - x) / mou, s = fin - mou * (u > 40 ? u : log1pf(expf(u)));
        const float k = marche(-300, 900, s), lat = melanger(30, 0.20f * recul, k), dessus = melanger(98, 0.13f * recul, k);
        const V3 o = plus(plus(fois(a, s - norme(e)), fois(droite, p->cote * lat)), fois(haut, dessus));   // vu de l'ancre
        c.p = plus(m->ancre, fois(tourner_z(o, p->cote * tour_doux(ti, 19, 0.6f)), serre));
        // Elle regarde l'ennemi, et un peu le tir tant qu'il est loin de lui
        const float part = 0.45f * (1 - marche(0.25f, 0.9f, m->parcouru / fmaxf(norme(e) - LASER_BOITE, 1)));
        const V3 ve = unitaire(moins(m->cible, c.p)), vt = unitaire(moins(plus(m->tir, fois(a, 250)), c.p));
        const V3 d = scalaire(ve, vt) > 0 && m->impact < 0 ? unitaire(plus(fois(ve, 1 - part), fois(vt, part))) : ve;
        c.vise = plus(c.p, fois(d, norme(moins(m->cible, c.p))));
        c.roulis = p->cote * 7 * (1 - marche(0, 0.8f, m->parcouru / fmaxf(norme(e), 1)));
        c.champ = melanger(50, 34, marche(0, 1, s / fmaxf(fin, 1))) - coup;
        return c;
    }
    const V3 vers_lui = fois(p->ecart, -1), h = norme(v3(vers_lui.x, vers_lui.y, 0)) > 1 ? unitaire(v3(vers_lui.x, vers_lui.y, 0)) : v3(-1, 0, 0);
    const int cible = p->genre == PRISE_CIBLE;
    const float phi = p->phi < 0 ? melanger(p->phi, 8, marche(0, 0.8f, ti)) : p->phi;   // d'en bas, elle remonte dès qu'il est touché : il tombe, et le sol est peut-être là
    const float tourne = tour_doux(m->t, cible ? 7 : 12, 0.5f) + tour_doux(ti, cible ? 12 : 8, 0.6f), loin = recul * (cible ? melanger(1.12f, 0.98f, marche(0, 1.2f, m->t)) : 1) * serre;
    const V3 o = tourner_z(h, p->cote * (p->theta - tourne));
    c.p = plus(m->ancre, fois(v3(o.x * cosf(phi / DEG), o.y * cosf(phi / DEG), sinf(phi / DEG)), loin));
    // Avant l'impact, un peu vers le vaisseau : les tirs ont la place d'arriver
    c.vise = plus(m->cible, fois(unitaire(vers_lui), cible ? 0.9f * p->rayon * expf(-ti / 0.3f) : 0));
    c.roulis = p->cote * 5 * expf(-m->t / 0.9f);
    c.champ = (cible ? 40 : 38) - 3 * marche(0, 1.5f, m->t) - coup;
    return c;
}

// La rotation d'une caméra du jeu : son avant est -x, sa droite +y, son haut +z
static Q4 q_de(V3 avant, V3 haut) {
    const V3 f = unitaire(avant);
    V3 r = vectoriel(f, haut);
    r = norme(r) > 0.01f ? unitaire(r) : a_droite(f);
    const V3 u = vectoriel(r, f), x = fois(f, -1);   // les colonnes de sa matrice : x, r, u
    const float t = x.x + r.y + u.z;
    Q4 q;
    if (t > 0) {
        const float s = 2 * sqrtf(1 + t);
        q = (Q4){(r.z - u.y) / s, (u.x - x.z) / s, (x.y - r.x) / s, s / 4};
    } else if (x.x > r.y && x.x > u.z) {
        const float s = 2 * sqrtf(1 + x.x - r.y - u.z);
        q = (Q4){s / 4, (r.x + x.y) / s, (u.x + x.z) / s, (r.z - u.y) / s};
    } else if (r.y > u.z) {
        const float s = 2 * sqrtf(1 + r.y - x.x - u.z);
        q = (Q4){(r.x + x.y) / s, s / 4, (u.y + r.z) / s, (u.x - x.z) / s};
    } else {
        const float s = 2 * sqrtf(1 + u.z - x.x - r.y);
        q = (Q4){(u.x + x.z) / s, (u.y + r.z) / s, s / 4, (x.y - r.x) / s};
    }
    const float n = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return (Q4){q.x / n, q.y / n, q.z / n, q.w / n};
}
static Q4 cadre_rotation(const Cadre *c) {
    const V3 f = unitaire(moins(c->vise, c->p)), r = a_droite(f), u = vectoriel(r, f);
    return q_de(f, plus(fois(u, cosf(c->roulis / DEG)), fois(r, sinf(c->roulis / DEG))));
}
static Q4 q_glisser(Q4 a, Q4 b, float k) {   // de a à b, par le plus court
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) b = (Q4){-b.x, -b.y, -b.z, -b.w}, d = -d;
    const float w = acosf(borne(d, -1, 1)), s = sinf(w), ka = s > 0.001f ? sinf((1 - k) * w) / s : 1 - k, kb = s > 0.001f ? sinf(k * w) / s : k;
    const Q4 q = {a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb};
    const float n = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return (Q4){q.x / n, q.y / n, q.z / n, q.w / n};
}
static float adouci(float a, float b, float x) {   // comme marche(), et sans à-coup d'accélération non plus
    const float t = borne((x - a) / (b - a), 0, 1);
    return t * t * t * (t * (6 * t - 15) + 10);
}

// Les places essayées autour de l'ennemi, dans l'ordre à partir d'une au hasard ; rend 0 quand il n'y en a plus
static int prise_variante(int genre, unsigned hasard_, int i, Prise *p) {
    static const float kCible[][2] = {{150, 9}, {138, 15}, {145, -7}, {122, 11}, {112, 17}, {160, 13}};
    static const float kEpave[][2] = {{140, 10}, {75, 14}, {118, -6}, {62, 9}, {100, 24}, {152, 20}};
    const int n = genre == PRISE_SUIVRE ? 2 : 12;
    if (i >= n) return 0;
    const unsigned k = (hasard_ + (unsigned)i * 5) % (unsigned)n;   // 5 : premier avec 12, toutes passent
    p->genre = genre, p->cote = k & 1 ? 1 : -1, p->theta = p->phi = 0;
    if (genre != PRISE_SUIVRE) {
        const float *v = (genre == PRISE_CIBLE ? kCible : kEpave)[k / 2];
        p->theta = v[0], p->phi = v[1];
    }
    return 1;
}

// Combien d'étapes un laser met à toucher un ennemi de cette taille à cette distance : sa boîte va loin devant lui
static float etapes_du_tir(float distance, float rayon) { return fmaxf(distance - LASER_BOITE - rayon, 0) / (LASER_VITESSE * ETAPE); }
// La vitesse du jeu pour qu'autant d'étapes durent `duree` secondes
static float vitesse_pour(float etapes, float duree, float bas, float haut) { return borne(etapes * ETAPE / fmaxf(duree, 0.05f), bas, haut); }
#endif
