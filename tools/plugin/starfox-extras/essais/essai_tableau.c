// essai_tableau.c : les instruments du cockpit, sans le jeu. Il compte leurs formes, vérifie leurs places, et peut les dessiner
// à leur place dans l'image, sur un tableau de bord schématique.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_tableau essai_tableau.c -lm
//   ./essai_tableau [dossier où écrire des images, en .svg]
#include "../starfox_extras.c"

static int g_faits, g_rates;
#define VOIR(ok, ...) do { g_faits++; if (!(ok)) { g_rates++; printf("RATÉ ligne %d : ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static FILE *g_svg;
static int g_formes, g_points;
static void compte(const float *xy, int n) {
    g_formes++, g_points += n;
    for (int i = 0; i < 2 * n; i++) VOIR(isfinite(xy[i]) && fabsf(xy[i]) < 1e5f, "un point à %f", xy[i]);
}
static void ecrire_points(const float *xy, int n) { for (int i = 0; i < n; i++) fprintf(g_svg, "%.2f,%.2f ", xy[2 * i], xy[2 * i + 1]); }
static void d_ligne(const SarHudCanvas *c, const float *xy, int n, int ferme, float e, uint32_t q) {
    (void)c, compte(xy, n);
    if (!g_svg) return;
    fprintf(g_svg, "<poly%s fill='none' stroke='rgb(%u,%u,%u)' stroke-opacity='%.3f' stroke-width='%.2f' points='", ferme ? "gon" : "line", q & 255, q >> 8 & 255, q >> 16 & 255, (q >> 24) / 255.0, e);
    ecrire_points(xy, n), fprintf(g_svg, "'/>\n");
}
static void d_plein(const SarHudCanvas *c, const float *xy, int n, uint32_t q) {
    (void)c, compte(xy, n);
    if (!g_svg) return;
    fprintf(g_svg, "<polygon fill='rgb(%u,%u,%u)' fill-opacity='%.3f' points='", q & 255, q >> 8 & 255, q >> 16 & 255, (q >> 24) / 255.0);
    ecrire_points(xy, n), fprintf(g_svg, "'/>\n");
}
static const char *g_dossier;

static Instruments g_i;
static float tirage(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
static void boite(Fil *f, V3 o, V3 d, float lacet, float tangage, int visee) {
    for (int k = 0; k < 8; k++) {
        V3 q = v3(o.x + (k & 1 ? d.x : -d.x), o.y + (k & 2 ? d.y : -d.y), o.z + (k & 4 ? d.z : -d.z));
        q = v3(q.x * cosf(lacet) + q.z * sinf(lacet), q.y, -q.x * sinf(lacet) + q.z * cosf(lacet));
        f->coin[k] = v3(q.x, q.y * cosf(tangage) - q.z * sinf(tangage), q.y * sinf(tangage) + q.z * cosf(tangage));
    }
    f->visee = visee;
}
static void scene(int n) {
    srand(3);
    g_i = (Instruments){.genre = ARWING, .bouclier = 0.82f, .laser = 1, .bombes = 3, .anneaux = 2, .abattus = 47, .charge = 0.35f, .energie = 0.7f, .equipier = {{1, 0.9f}, {1, 0.45f}, {1, 0.2f}},
                        .portee = 9000, .vie = -1, .partie = -1, .ralenti = 1, .reserve = 0.8f, .t = 3.1f, .age = 5};
    for (int k = 0; k < 14; k++) g_i.echo[g_i.nechos++] = (Echo){tirage(-0.5f, 0.5f), tirage(0.1f, 0.95f), tirage(-0.2f, 0.2f), k % 5 == 4 ? E_OBJET : E_ENNEMI};
    for (int k = 0; k < 3; k++) g_i.echo[g_i.nechos++] = (Echo){-0.25f + 0.25f * (float)k, k == 1 ? -0.2f : 0.12f, 0, E_AMI};
    if (n == 1) {   // verrouillé, sur un trajet
        g_i.verrou = g_i.atteint = 1, g_i.dist = 3240, g_i.vie = 0.6f, g_i.a_portee = 0.6f, g_i.echo[2].genre = E_CIBLE;
        strcpy(g_i.quoi, "FIGHTER");
        boite(&g_i.fil[0], v3(0, 0, 0), v3(0.18f, 0.14f, 0.6f), 0.7f, -0.3f, 0);
        boite(&g_i.fil[1], v3(0.55f, 0, 0.1f), v3(0.4f, 0.04f, 0.2f), 0.7f, -0.3f, 0);
        boite(&g_i.fil[2], v3(-0.55f, 0, 0.1f), v3(0.4f, 0.04f, 0.2f), 0.7f, -0.3f, 0);
        g_i.nfils = 3;
    }
    if (n == 2) {   // un boss en zone ouverte, une aile en moins, au ralenti
        g_i.libre = 1, g_i.verrou = 1, g_i.partie = 2, g_i.dist = 7800, g_i.vie = 0.35f, g_i.a_portee = 1.3f, g_i.echo[2] = (Echo){0.5f, 0.55f, 0.15f, E_BOSS}, g_i.echo[3] = (Echo){0.55f, 0.6f, 0.1f, E_CIBLE};
        g_i.bouclier = 0.22f, g_i.aile[0] = 2, g_i.aile[1] = 1, g_i.ralenti = 2, g_i.reserve = 0.4f, g_i.surchauffe = 1, g_i.laser = 0, g_i.bombes = 0, g_i.charge = 0.9f, g_i.touche = 0.4f;
        strcpy(g_i.quoi, "BOSS");
        for (int k = 0; k < 7; k++) boite(&g_i.fil[k], v3(tirage(-0.6f, 0.6f), tirage(-0.5f, 0.5f), tirage(-0.5f, 0.5f)), v3(tirage(0.1f, 0.35f), tirage(0.1f, 0.3f), tirage(0.1f, 0.3f)), 0.5f, -0.2f, k == 2);
        g_i.nfils = 7;
    }
    if (n == 3) g_i.cherche = 1, g_i.genre = LANDMASTER, g_i.bombes = -1, g_i.pousse = 1, g_i.laser = 2;
}

// Un tableau de bord schématique, d'après les mesures du modèle : la casquette, la planche, les montants
static void face(const SarHudCanvas *c, const V3 *p, int n, uint32_t q) {
    float s[2 * 12];
    for (int k = 0; k < n; k++) vers_image(c, p[k], s + 2 * k);
    c->fill(c, s, n, q);
}
static void decor(const SarHudCanvas *c) {
    const V3 capot[4] = {{-8.9f, -7, 15.2f}, {-8.9f, 7, 15.2f}, {-7.6f, 7, 14.5f}, {-7.6f, -7, 14.5f}}, planche[4] = {{-7.6f, -7, 14.5f}, {-7.6f, 7, 14.5f}, {-1.5f, 7, 12.9f}, {-1.5f, -7, 12.9f}};
    face(c, planche, 4, 0xFF2A2622u), face(c, capot, 4, 0xFF46403Au);
    for (int e = 0; e < 3; e++) face(c, kEcrans[e].coin, 4, 0xFF101010u);
}
static void image(const char *nom, float l, float h) {
    SarHudCanvas c = {.size = sizeof c, .width = l, .height = h, .scale = h / 1080, .dt = 0.006f, .polyline = d_ligne, .fill = d_plein};
    if (g_dossier) {
        char chemin[512];
        snprintf(chemin, sizeof chemin, "%s/%s.svg", g_dossier, nom);
        g_svg = fopen(chemin, "w");
        fprintf(g_svg, "<svg xmlns='http://www.w3.org/2000/svg' width='%.0f' height='%.0f' viewBox='0 0 %.0f %.0f'>\n<defs><linearGradient id='c' x1='0' x2='0' y1='0' y2='1'><stop offset='0' stop-color='#2a4a78'/><stop offset='.7' stop-color='#9fb6c8'/></linearGradient></defs><rect width='100%%' height='100%%' fill='url(#c)'/>\n", l, h, l, h);
    }
    decor(&c);
    g_formes = g_points = 0;
    tableau_dessiner(&c, &g_i, 1, 1);
    if (g_dossier) printf("%s : %d formes, %d points\n", nom, g_formes, g_points);
    VOIR(g_formes < 760 && g_points < 9000, "%s : %d formes, %d points", nom, g_formes, g_points);
    if (g_svg) fprintf(g_svg, "</svg>\n"), fclose(g_svg), g_svg = NULL;
}

int main(int n, char **a) {
    g_dossier = n > 1 ? a[1] : NULL;
    static const struct { const char *nom; float l, h; } vues[] = {{"large", 3440, 1440}, {"tele", 3840, 2160}, {"deck", 1280, 800}, {"petite", 1280, 720}};
    for (int k = 0; k < 4; k++)
        for (int s = 0; s < 4; s++) {
            char nom[64];
            snprintf(nom, sizeof nom, "%s_%d", vues[k].nom, s);
            scene(s), image(nom, vues[k].l, vues[k].h);
        }
    printf("%d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
