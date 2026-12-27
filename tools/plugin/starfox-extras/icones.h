// Les icônes des boutons PlayStation et Xbox, dessinées ici : le jeu n'a que celles de la Switch. Même facture que les
// siennes : une forme pleine où le signe est découpé, blanche, que le jeu teinte de la couleur du texte. Chacune prend la
// place d'une image que le jeu ne montre jamais sur PC (boutons d'une manette Nintendo 64, d'un Joy-Con seul), dans son
// format : BC7 sRGB, une seule taille, rangée par « GOB » de 64 × 8 octets, couleur prémultipliée.
#ifndef ICONES_H
#define ICONES_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    I_CROIX, I_ROND, I_CARRE, I_TRIANGLE, I_L1, I_R1, I_L2, I_R2, I_OPTIONS, I_CREATE, I_SHARE, I_PAVE,   // PlayStation
    I_LB, I_RB, I_LT, I_RT, I_VIEW,                                                                 // Xbox (Menu : I_OPTIONS)
    I_AUTRE,   // un bouton sans icône (palette, Guide, micro), ou aucun
    I_NB
};
// L'image prise (button_prompt_switch_<image>.png), sa taille, et l'entrée de game_control.glyphs qui la porte. Le jeu
// agrandit certaines entrées (« extra_scale_factor » : 0,21) : ses propres L, R, ZL et ZR, et ici sl, sr, n64-z,
// n64-stick et n64-stick_down.
static const struct { const char *image, *entree; int l, h; } kIcones[I_NB] = {
    [I_CROIX] = {"n64-c_down", "n64_k_key_pad_left_stick_button", 144, 144},
    [I_ROND] = {"n64-c_right", "n64_k_key_pad_right_stick_button", 144, 144},
    [I_CARRE] = {"n64-c_left", "n64_k_key_pad_y", 144, 144},
    [I_TRIANGLE] = {"n64-c_up", "n64_k_key_pad_x", 144, 144},
    [I_L1] = {"sl", "single_joycon_k_key_pad_left_sl", 176, 144},
    [I_R1] = {"sr", "single_joycon_k_key_pad_left_sr", 176, 144},
    [I_L2] = {"n64-z", "n64_k_key_pad_zl", 144, 144},
    [I_R2] = {"n64-stick_down", "n64_pad_stick_d", 144, 144},
    [I_OPTIONS] = {"n64-start", "n64_k_key_pad_plus", 144, 144},
    [I_CREATE] = {"n64-dpad_up", "n64_k_key_pad_up", 144, 144},
    [I_SHARE] = {"n64-dpad_down", "n64_k_key_pad_down", 144, 144},
    [I_PAVE] = {"n64-dpad_left", "n64_k_key_pad_left", 144, 144},
    [I_VIEW] = {"n64-dpad_right", "n64_k_key_pad_right", 144, 144},
    [I_LB] = {"dpad2_left", "single_joycon_k_key_pad_b", 152, 152},
    [I_RB] = {"dpad2_right", "single_joycon_k_key_pad_x", 152, 152},
    [I_LT] = {"dpad2_up", "single_joycon_k_key_pad_y", 152, 152},
    [I_RT] = {"dpad2_down", "single_joycon_k_key_pad_a", 152, 152},
    [I_AUTRE] = {"n64-stick", "n64_k_key_pad_left_stick", 144, 144},
};

// ----------------------------------------------------------------------------- les formes : distance au bord, négative dedans

static float dist_segment(float x, float y, float x0, float y0, float x1, float y1) {
    const float dx = x1 - x0, dy = y1 - y0, t = fmaxf(0, fminf(1, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)));
    return hypotf(x - x0 - t * dx, y - y0 - t * dy);
}
// Un trait d'épaisseur e, aux bouts droits
static float barre(float x, float y, float x0, float y0, float x1, float y1, float e) {
    const float l = hypotf(x1 - x0, y1 - y0), c = (x1 - x0) / l, s = (y1 - y0) / l;
    const float u = fabsf((x - (x0 + x1) / 2) * c + (y - (y0 + y1) / 2) * s) - l / 2, v = fabsf((y - (y0 + y1) / 2) * c - (x - (x0 + x1) / 2) * s) - e / 2;
    return hypotf(fmaxf(u, 0), fmaxf(v, 0)) + fminf(fmaxf(u, v), 0);
}
// Un arc de cercle d'épaisseur e, de l'angle a0 à a1 (degrés, dans le sens des aiguilles d'une montre depuis la droite)
static float arc(float x, float y, float cx, float cy, float r, float a0, float a1, float e) {
    const float rad = 0.017453293f, milieu = (a0 + a1) / 2;
    float a = atan2f(y - cy, x - cx) / rad - milieu;
    a -= 360 * roundf(a / 360);
    if (fabsf(a) <= (a1 - a0) / 2) return fabsf(hypotf(x - cx, y - cy) - r) - e / 2;
    const float b = (a > 0 ? a1 : a0) * rad;
    return hypotf(x - cx - r * cosf(b), y - cy - r * sinf(b)) - e / 2;
}
// Un rectangle aux coins arrondis : rayons en haut à gauche, en haut à droite, en bas
static float cadre(float x, float y, float x0, float y0, float x1, float y1, float hg, float hd, float bas) {
    const float px = x - (x0 + x1) / 2, py = y - (y0 + y1) / 2, r = py > 0 ? bas : px < 0 ? hg : hd;
    const float qx = fabsf(px) - (x1 - x0) / 2 + r, qy = fabsf(py) - (y1 - y0) / 2 + r;
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
}

// Une lettre de 64 de haut, aux traits de 12, dont le coin haut gauche est à l'origine
static float largeur(char c) { return c == 'L' ? 36 : c == '1' ? 23 : c == '2' ? 40 : 43; }
static float lettre(char c, float x, float y) {
    const float e = 12;
    float d = 1e9f;
#define TRAIT(...) d = fminf(d, barre(x, y, __VA_ARGS__, e))
#define ARC(...) d = fminf(d, arc(x, y, __VA_ARGS__, e))
    switch (c) {
    case 'L': TRAIT(6, 0, 6, 64), TRAIT(0, 58, 36, 58); break;
    case 'T': TRAIT(0, 6, 43, 6), TRAIT(21.5f, 0, 21.5f, 64); break;
    case 'R':
        TRAIT(6, 0, 6, 64), TRAIT(0, 6, 22, 6), TRAIT(6, 36, 22, 36), ARC(22, 21, 15, -90, 90), TRAIT(21.5f, 38, 38, 68);
        break;
    case 'B':
        TRAIT(6, 0, 6, 64), TRAIT(0, 6, 23, 6), TRAIT(6, 32, 24, 32), TRAIT(0, 58, 24, 58), ARC(23, 19, 13, -90, 90);
        ARC(24, 45, 13, -90, 90);
        break;
    case '1': TRAIT(17, 0, 17, 64), TRAIT(17, 4, 0, 17); break;
    case '2': ARC(19, 21, 15, -175, 38), TRAIT(30.8f, 30.2f, 5, 59), TRAIT(0, 58, 40, 58); break;
    }
#undef TRAIT
#undef ARC
    return fmaxf(d, fmaxf(-y, y - 64));   // les traits penchés dépassent : coupés en haut et en bas
}
// Deux lettres, centrées en (cx, cy), agrandies k fois
static float mot(const char *deux, float x, float y, float cx, float cy, float k) {
    const float l0 = largeur(deux[0]), l1 = largeur(deux[1]), ecart = 9;
    x = (x - cx) / k + (l0 + ecart + l1) / 2, y = (y - cy) / k + 32;
    return k * fminf(lettre(deux[0], x, y), lettre(deux[1], x - l0 - ecart, y));
}

// Ce que l'icône couvre du point (x, y), de 0 à 1
static float couvre(float d) { return fmaxf(0, fminf(1, 0.5f - d)); }
static float icone_en(int i, float x, float y) {
    float fond = hypotf(x - 72, y - 72) - 69, signe = 1e9f;   // le disque des boutons du jeu
#define SIGNE(...) signe = fminf(signe, __VA_ARGS__)
    switch (i) {
    case I_CROIX: SIGNE(barre(x, y, 43, 43, 101, 101, 11)), SIGNE(barre(x, y, 101, 43, 43, 101, 11)); break;
    case I_ROND: SIGNE(fabsf(hypotf(x - 72, y - 72) - 31) - 5.5f); break;
    case I_CARRE: SIGNE(fabsf(cadre(x, y, 45, 45, 99, 99, 0, 0, 0)) - 5.5f); break;
    case I_TRIANGLE:
        SIGNE(dist_segment(x, y, 72, 35, 105, 92) - 5.5f), SIGNE(dist_segment(x, y, 105, 92, 39, 92) - 5.5f);
        SIGNE(dist_segment(x, y, 39, 92, 72, 35) - 5.5f);
        break;
    case I_L1: fond = cadre(x, y, 3, 3, 173, 141, 58, 12, 24), signe = mot("L1", x, y, 88, 75, 1); break;
    case I_R1: fond = cadre(x, y, 3, 3, 173, 141, 12, 58, 24), signe = mot("R1", x, y, 88, 75, 1); break;
    case I_L2: fond = cadre(x, y, 2, 3, 142, 141, 50, 50, 24), signe = mot("L2", x, y, 72, 77, 1); break;
    case I_R2: fond = cadre(x, y, 2, 3, 142, 141, 50, 50, 24), signe = mot("R2", x, y, 72, 77, 1); break;
    // ces quatre-là ne sont pas agrandies par le jeu : elles prennent toute l'image
    case I_LB: fond = cadre(x, y, 1, 5, 151, 147, 60, 13, 26), signe = mot("LB", x, y, 78, 78, 1.18f); break;
    case I_RB: fond = cadre(x, y, 1, 5, 151, 147, 13, 60, 26), signe = mot("RB", x, y, 74, 78, 1.18f); break;
    case I_LT: fond = cadre(x, y, 1, 5, 151, 147, 53, 53, 26), signe = mot("LT", x, y, 76, 80, 1.18f); break;
    case I_RT: fond = cadre(x, y, 1, 5, 151, 147, 53, 53, 26), signe = mot("RT", x, y, 76, 80, 1.18f); break;
    case I_OPTIONS:
        for (int k = -1; k <= 1; k++) SIGNE(barre(x, y, 42, 72 + 21 * (float)k, 102, 72 + 21 * (float)k, 11));
        break;
    case I_CREATE:   // trois rayons
        for (int k = -1; k <= 1; k++) {
            const float a = 0.56f * (float)k, s = sinf(a), c = cosf(a);
            SIGNE(barre(x, y, 72 + 38 * s, 122 - 38 * c, 72 + 80 * s, 122 - 80 * c, 11));
        }
        break;
    case I_SHARE:   // une flèche qui sort d'un bac
        SIGNE(barre(x, y, 47, 70, 47, 107, 11)), SIGNE(barre(x, y, 97, 70, 97, 107, 11)), SIGNE(barre(x, y, 42, 102, 102, 102, 11));
        SIGNE(barre(x, y, 72, 40, 72, 86, 11)), SIGNE(dist_segment(x, y, 72, 38, 56, 54) - 5.5f), SIGNE(dist_segment(x, y, 72, 38, 88, 54) - 5.5f);
        break;
    case I_PAVE:   // le pavé tactile, et un doigt posé
        fond = cadre(x, y, 2, 26, 142, 118, 18, 18, 30);
        SIGNE(fabsf(hypotf(x - 72, y - 72) - 20) - 4.5f), SIGNE(hypotf(x - 72, y - 72) - 6);
        break;
    case I_VIEW:   // deux fenêtres l'une sur l'autre
        SIGNE(fabsf(cadre(x, y, 62, 62, 104, 100, 0, 0, 0)) - 5);
        SIGNE(fmaxf(fabsf(cadre(x, y, 40, 44, 82, 82, 0, 0, 0)) - 5, 11 - cadre(x, y, 62, 62, 104, 100, 0, 0, 0)));
        break;
    case I_AUTRE:   // trois points, sur un disque plus petit : le jeu l'agrandit
        fond += 12;
        for (int k = -1; k <= 1; k++) SIGNE(hypotf(x - 72 - 24 * (float)k, y - 72) - 6.5f);
        break;
    }
#undef SIGNE
    return couvre(fond) * (1 - couvre(signe));
}

// ------------------------------------------------------------------------------------------------------------ l'encodage

static float vers_srgb(float v) { return v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1 / 2.4f) - 0.055f; }
static float de_srgb(float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }

typedef struct { uint8_t *o; int n; } Bits;
static void bits(Bits *b, unsigned v, int n) {
    for (int k = 0; k < n; k++, b->n++) b->o[b->n >> 3] |= (uint8_t)((v >> k & 1) << (b->n & 7));
}

// Un bloc BC7 de mode 6 : seize transparences sur la droite qui joint deux couples (couleur, transparence). La couleur
// prémultipliée vaut la transparence, mais elle est rangée en sRGB : entre les deux bouts la droite n'est qu'approchée,
// et l'indice choisi partage l'erreur entre les deux.
static void bloc(const float a[16], uint8_t o[16]) {
    static const uint8_t poids[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    memset(o, 0, 16);
    float lo = 1, hi = 0;
    for (int k = 0; k < 16; k++) lo = fminf(lo, a[k]), hi = fmaxf(hi, a[k]);
    if (hi <= 0) lo = hi = 0;
    int bout[2][2], p[2];   // [bout][couleur, transparence], sur 8 bits, le dernier commun au bout
    for (int k = 0; k < 2; k++) {
        const float v = k ? hi : lo;
        const int c = (int)(255 * vers_srgb(v) + 0.5f), t = (int)(255 * v + 0.5f);
        p[k] = v >= 0.5f;   // 0 et 255 exacts aux deux extrêmes
        bout[k][0] = (c & ~1) | p[k], bout[k][1] = (t & ~1) | p[k];
    }
    float coul[16], tran[16];
    for (int k = 0; k < 16; k++) {
        coul[k] = de_srgb((float)(((64 - poids[k]) * bout[0][0] + poids[k] * bout[1][0] + 32) >> 6) / 255);
        tran[k] = (float)(((64 - poids[k]) * bout[0][1] + poids[k] * bout[1][1] + 32) >> 6) / 255;
    }
    int ind[16];
    for (int k = 0; k < 16; k++) {
        float mieux = 1e9f;
        ind[k] = 0;
        for (int j = 0; j < 16; j++) {
            const float ec = coul[j] - a[k], et = tran[j] - a[k], e = ec * ec + et * et;
            if (e < mieux) mieux = e, ind[k] = j;
        }
    }
    int a0 = 0, a1 = 1;
    if (ind[0] >= 8) {   // le premier indice n'a que trois bits : les bouts s'échangent
        a0 = 1, a1 = 0;
        for (int k = 0; k < 16; k++) ind[k] = 15 - ind[k];
    }
    Bits b = {o, 0};
    bits(&b, 0x40, 7);
    for (int c = 0; c < 4; c++) bits(&b, (unsigned)bout[a0][c == 3] >> 1, 7), bits(&b, (unsigned)bout[a1][c == 3] >> 1, 7);
    bits(&b, (unsigned)p[a0], 1), bits(&b, (unsigned)p[a1], 1);
    for (int k = 0; k < 16; k++) bits(&b, (unsigned)ind[k], k ? 4 : 3);
}

// Le fichier de l'icône i (« ….png.0.nvn_gen2.raw »), à libérer ; NULL sans mémoire
static uint8_t *icone_fichier(int i, size_t *taille) {
    const int l = kIcones[i].l / 4, h = kIcones[i].h / 4;           // en blocs de 4 × 4, de 16 octets
    const int gobs = (l * 16 + 63) / 64, rangs = (h + 7) / 8;       // un GOB : 64 octets de large, 8 rangées de blocs
    *taille = (size_t)(gobs * rangs * 512);
    uint8_t *o = calloc(1, *taille);
    for (int y = 0; o && y < h; y++)
        for (int x = 0; x < l; x++) {
            float a[16];
            for (int k = 0; k < 16; k++) a[k] = icone_en(i, (float)(4 * x + k % 4) + 0.5f, (float)(4 * y + k / 4) + 0.5f);
            const int b = x * 16, yy = y % 8;
            const int place = (yy & 1) << 4 | (yy & 2) << 4 | (b & 16) << 2 | (yy & 4) << 5 | (b & 32) << 3;
            bloc(a, o + (y / 8 * gobs + b / 64) * 512 + place);
        }
    return o;
}

#endif
