// sons.h : les sons du marqueur, calculés au démarrage (aucun son du jeu ni d'un autre jeu).
//
// Trois styles, chacun avec un coup (trois hauteurs voisines, jouées à tour de rôle) et un ennemi abattu. Même
// construction pour tous, de quoi être plein sans être perçant :
//   - une attaque très courte, un souffle grave ou médium plutôt qu'un tic aigu ;
//   - un corps entre 150 et 600 Hz qui descend vite, saturé : ses harmoniques l'entendent aussi sur de petits haut-parleurs ;
//   - la couleur (laser, bouclier) plus bas dans le mixage, en dessous de 2 kHz ;
//   - presque rien au-dessus de 4 kHz, et une fin avant le coup suivant du tir rapide (117 ms).
#ifndef SONS_H
#define SONS_H
#include <math.h>
#include <stdint.h>

#define SONS_HZ 48000
enum { SON_PLASMA, SON_DOUBLE, SON_BOUCLIER, SONS_STYLES };
enum { SON_COUP_N = SONS_HZ * 115 / 1000, SON_ABATTU_N = SONS_HZ * 420 / 1000 };

typedef struct {
    float a1, a2, b0, b1, b2, x1, x2, y1, y2;
} Filtre;
static Filtre passe_bas(float f, float q) {
    const float w = 6.2831853f * f / SONS_HZ, c = cosf(w), al = sinf(w) / (2 * q), a0 = 1 + al;
    return (Filtre){.a1 = -2 * c / a0, .a2 = (1 - al) / a0, .b0 = (1 - c) / 2 / a0, .b1 = (1 - c) / a0, .b2 = (1 - c) / 2 / a0};
}
static Filtre passe_bande(float f, float q) {
    const float w = 6.2831853f * f / SONS_HZ, al = sinf(w) / (2 * q), a0 = 1 + al;
    return (Filtre){.a1 = -2 * cosf(w) / a0, .a2 = (1 - al) / a0, .b0 = al / a0, .b1 = 0, .b2 = -al / a0};
}
static float filtrer(Filtre *f, float x) {
    const float y = f->b0 * x + f->b1 * f->x1 + f->b2 * f->x2 - f->a1 * f->y1 - f->a2 * f->y2;
    f->x2 = f->x1, f->x1 = x, f->y2 = f->y1, f->y1 = y;
    return y;
}
static float hasard(uint32_t *g) {
    *g = *g * 1664525u + 1013904223u;
    return (float)(*g >> 16) / 32768.0f - 1.0f;
}
// Montée en `monte` secondes (arrondie), puis descente exponentielle ; nulle avant t = 0
static float enveloppe(float t, float monte, float chute) {
    if (t <= 0) return 0;
    return (t < monte ? 0.5f - 0.5f * cosf(3.1415927f * t / monte) : 1.0f) * expf(-t * chute);
}
static float sature(float x, float force) { return tanhf(x * force) / tanhf(force); }
// Un cycle doux : une sinusoïde et un peu de sa troisième harmonique (entre sinus et triangle)
static float doux(float phase) { return sinf(6.2831853f * phase) - 0.11f * sinf(3 * 6.2831853f * phase); }

static void son_fin(float *s, int n, float crete) {   // ramené à cette crête, et une fin sans claquement
    float m = 1e-6f;
    for (int i = 0; i < n; i++) m = fmaxf(m, fabsf(s[i]));
    for (int i = 0; i < n; i++) s[i] *= crete / m * fminf(1, (float)(n - 1 - i) / 480.0f);
}

// Un coup au but. h : la hauteur (1 : celle du style).
static void son_coup(float *s, int style, float h) {
    float corps = 0, zap = 0, mod = 0;
    uint32_t g = 0x2A6F1Bu;
    Filtre souffle = passe_bande(style == SON_DOUBLE ? 2100 : style == SON_PLASMA ? 1700 : 1400, 0.7f);
    Filtre sortie = passe_bas(4200, 0.7f);
    for (int i = 0; i < SON_COUP_N; i++) {
        const float t = (float)i / SONS_HZ;
        const float bruit = filtrer(&souffle, hasard(&g));
        float x = 0;
        if (style == SON_PLASMA) {   // un impact de plasma : un coup sourd et une courte décharge qui tombe
            corps += (165.0f + 330.0f * expf(-t * 60.0f)) * h / SONS_HZ;
            zap += (560.0f + 1250.0f * expf(-t * 60.0f)) * h / SONS_HZ;
            x = sature(sinf(6.2831853f * corps) * enveloppe(t, 0.0015f, 52), 2.6f) * 0.72f + sature(doux(zap) * enveloppe(t, 0.0015f, 62), 1.8f) * 0.42f +
                bruit * enveloppe(t, 0.0006f, 190) * 1.5f;
        } else if (style == SON_DOUBLE) {   // deux temps très rapprochés, « ta-toc » : on l'entend même sous les explosions
            const float t2 = t - 0.026f;
            zap += (780.0f + 700.0f * expf(-t * 130.0f)) * h / SONS_HZ;
            if (t2 > 0) corps += (215.0f + 420.0f * expf(-t2 * 80.0f)) * h / SONS_HZ;
            x = sature(doux(zap) * enveloppe(t, 0.001f, 110), 1.6f) * 0.55f + bruit * (enveloppe(t, 0.0005f, 380) * 1.1f + enveloppe(t2, 0.0005f, 230) * 1.4f) +
                sature(sinf(6.2831853f * corps) * enveloppe(t2, 0.0012f, 68), 3.0f) * 0.80f;
        } else {   // un bouclier qui encaisse : une cloche d'énergie grave (modulation de fréquence) sur un coup sourd
            mod += 415.0f * 1.5f * h / SONS_HZ;
            zap += 415.0f * h / SONS_HZ;
            corps += (120.0f + 210.0f * expf(-t * 55.0f)) * h / SONS_HZ;
            x = sinf(6.2831853f * zap + 2.8f * expf(-t * 38.0f) * sinf(6.2831853f * mod)) * enveloppe(t, 0.002f, 40) * 0.70f +
                sature(sinf(6.2831853f * corps) * enveloppe(t, 0.0015f, 50), 2.2f) * 0.62f + bruit * enveloppe(t, 0.0008f, 210) * 1.2f;
        }
        s[i] = filtrer(&sortie, sature(x, 1.3f));
    }
    static const float crete[SONS_STYLES] = {0.76f, 0.57f, 0.84f};   // la même force à l'oreille (pondération A) pour les trois
    son_fin(s, SON_COUP_N, crete[style]);
}

// Un ennemi abattu : le même matériau en plus grand, un coup grave long et deux notes qui montent (une quinte)
static void son_abattu(float *s, int style) {
    static const struct { float note, ecart, brillance, corps; } k[SONS_STYLES] = {
        [SON_PLASMA] = {392.00f, 0.075f, 1.6f, 66}, [SON_DOUBLE] = {440.00f, 0.060f, 1.9f, 74}, [SON_BOUCLIER] = {466.16f, 0.085f, 2.6f, 62}};
    float corps = 0, p1 = 0, p2 = 0;
    uint32_t g = 0x51C3E7u;
    Filtre souffle = passe_bas(1500, 0.7f), sortie = passe_bas(4000, 0.7f);
    for (int i = 0; i < SON_ABATTU_N; i++) {
        const float t = (float)i / SONS_HZ, t2 = t - k[style].ecart;
        corps += (k[style].corps + 170.0f * expf(-t * 24.0f)) / SONS_HZ;
        p1 += k[style].note / SONS_HZ, p2 += k[style].note * 1.5f / SONS_HZ;
        const float b = k[style].brillance;
        const float n1 = sinf(6.2831853f * p1 + b * expf(-t * 18.0f) * sinf(6.2831853f * p1 * 2.0f));
        const float n2 = sinf(6.2831853f * p2 + b * expf(-t2 * 14.0f) * sinf(6.2831853f * p2 * 2.0f));
        const float x = sature(sinf(6.2831853f * corps) * enveloppe(t, 0.002f, 15), 2.6f) * 0.62f + n1 * enveloppe(t, 0.003f, 17) * 0.46f +
                        n2 * enveloppe(t2, 0.003f, 12) * 0.56f + filtrer(&souffle, hasard(&g)) * enveloppe(t, 0.001f, 26) * 0.70f;
        s[i] = filtrer(&sortie, sature(x, 1.4f));
    }
    son_fin(s, SON_ABATTU_N, 0.68f);
}

// La visée et le ralenti : ronds et plus discrets que les coups, qui les couvrent sans qu'on les perde.
enum { SON_VERROU, SON_SUIVANTE, SON_RALENTIR, SON_REPRENDRE, SON_CASSE, SON_FILM, SON_IMPACT, SONS_VISEE };
enum { SON_VISEE_N = SONS_HZ * 1300 / 1000 };   // le plus long
static const int kSonsVisee[SONS_VISEE] = {SONS_HZ * 130 / 1000, SONS_HZ * 60 / 1000, SONS_HZ * 520 / 1000, SONS_HZ * 300 / 1000, SONS_HZ * 430 / 1000, SONS_HZ * 700 / 1000, SON_VISEE_N};
static void son_visee(float *s, int quel) {
    const int n = kSonsVisee[quel];
    float p1 = 0, p2 = 0;
    uint32_t g = 0x77A1D3u;
    Filtre souffle = passe_bas(quel == SON_RALENTIR ? 520 : quel == SON_CASSE ? 900 : quel == SON_IMPACT ? 420 : 760, 0.8f), sortie = passe_bas(2600, 0.7f);
    Filtre file = passe_bande(620, 0.9f);
    for (int i = 0; i < n; i++) {
        const float t = (float)i / SONS_HZ, k = (float)i / (float)n;
        float x = 0;
        if (quel == SON_VERROU) {   // deux notes qui montent (une quarte), la seconde tenue
            const float t2 = t - 0.045f;
            p1 += 494.0f / SONS_HZ, p2 += 659.3f / SONS_HZ;
            x = doux(p1) * enveloppe(t, 0.004f, 42) * 0.8f + doux(p2) * enveloppe(t2, 0.004f, 30);
        } else if (quel == SON_SUIVANTE) {   // une seule, brève
            p1 += 587.3f / SONS_HZ;
            x = doux(p1) * enveloppe(t, 0.003f, 60);
        } else if (quel == SON_CASSE) {   // une aile qui cède : un coup sourd qui tombe, puis deux craquements de métal, graves
            const float t2 = t - 0.055f, t3 = t - 0.135f;
            p1 += (58.0f + 150.0f * expf(-t * 22.0f)) / SONS_HZ, p2 += 143.0f / SONS_HZ;
            const float craque = enveloppe(t, 0.001f, 34) + 0.8f * enveloppe(t2, 0.001f, 42) + 0.6f * enveloppe(t3, 0.001f, 26);
            x = sature(sinf(6.2831853f * p1) * enveloppe(t, 0.002f, 11), 2.4f) * 0.75f + filtrer(&souffle, hasard(&g)) * craque * 1.5f +
                sinf(6.2831853f * p2 + 2.2f * expf(-t * 12.0f) * sinf(6.2831853f * p2 * 1.41f)) * enveloppe(t2, 0.002f, 16) * 0.35f;
        } else if (quel == SON_FILM) {   // l'image part avec le tir : un souffle qui enfle et retombe, sur une note grave qui plonge
            const float e = sinf(3.1415927f * sqrtf(k)), b = hasard(&g);
            p1 += (52.0f + 70.0f * expf(-t * 5.0f)) / SONS_HZ;
            x = filtrer(&file, b) * e * e * 2.2f + sature(sinf(6.2831853f * p1) * enveloppe(t, 0.05f, 5), 1.8f) * 0.7f;
        } else if (quel == SON_IMPACT) {   // l'impact au ralenti : un coup très grave et long, un grondement qui s'éloigne, à peine de métal
            const float t2 = t - 0.11f;
            p1 += (31.0f + 92.0f * expf(-t * 9.0f)) / SONS_HZ, p2 += 88.0f / SONS_HZ;
            x = sature(sinf(6.2831853f * p1) * enveloppe(t, 0.003f, 3.4f), 3.2f) * 0.85f + filtrer(&souffle, hasard(&g)) * (enveloppe(t, 0.002f, 7) * 1.6f + enveloppe(t2, 0.08f, 3.2f) * 0.8f) +
                sinf(6.2831853f * p2 + 1.8f * expf(-t * 5.0f) * sinf(6.2831853f * p2 * 1.51f)) * enveloppe(t, 0.004f, 6) * 0.22f;
        } else {   // une note qui glisse, vers le bas pour ralentir, vers le haut pour reprendre, dans un souffle
            const int bas = quel == SON_RALENTIR;
            const float f = bas ? 70.0f + 260.0f * expf(-t * 7.0f) : 95.0f + 230.0f * k * k;
            p1 += f / SONS_HZ, p2 += f * 1.5f / SONS_HZ;
            const float e = bas ? enveloppe(t, 0.02f, 5.5f) : sinf(3.1415927f * k);
            x = sature(sinf(6.2831853f * p1) * e, 2.0f) * 0.8f + doux(p2) * e * 0.22f + filtrer(&souffle, hasard(&g)) * e * 1.1f;
        }
        s[i] = filtrer(&sortie, sature(x, 1.2f));
    }
    static const float crete[SONS_VISEE] = {0.34f, 0.26f, 0.60f, 0.42f, 0.74f, 0.50f, 0.88f};
    son_fin(s, n, crete[quel]);
}
#endif
