// essai_tableau.c : les instruments du cockpit, sans le jeu. Il compte leurs formes, vérifie leurs places, et peut les dessiner
// à leur place dans l'image, sur un tableau de bord schématique.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_tableau essai_tableau.c -lm
//   ./essai_tableau [dossier où écrire des images, en .svg]
#include "../starfox_extras.c"

static int g_faits, g_rates;
#define VOIR(ok, ...) do { g_faits++; if (!(ok)) { g_rates++; printf("RATÉ ligne %d : ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static FILE *g_svg;
static int g_formes, g_points;
static uint32_t g_somme;   // de tout ce qui est dessiné
static void compte(const float *xy, int n, uint32_t q) {
    g_formes++, g_points += n, g_somme = g_somme * 31 + q;
    for (int i = 0; i < 2 * n; i++) g_somme = g_somme * 31 + (uint32_t)(int32_t)(xy[i] * 16);
    for (int i = 0; i < 2 * n; i++) VOIR(isfinite(xy[i]) && fabsf(xy[i]) < 1e5f, "un point à %f", xy[i]);
}
static void ecrire_points(const float *xy, int n) { for (int i = 0; i < n; i++) fprintf(g_svg, "%.2f,%.2f ", xy[2 * i], xy[2 * i + 1]); }
static void d_ligne(const SarHudCanvas *c, const float *xy, int n, int ferme, float e, uint32_t q) {
    (void)c, compte(xy, n, q);
    if (!g_svg) return;
    fprintf(g_svg, "<poly%s fill='none' stroke='rgb(%u,%u,%u)' stroke-opacity='%.3f' stroke-width='%.2f' points='", ferme ? "gon" : "line", q & 255, q >> 8 & 255, q >> 16 & 255, (q >> 24) / 255.0, e);
    ecrire_points(xy, n), fprintf(g_svg, "'/>\n");
}
static void d_plein(const SarHudCanvas *c, const float *xy, int n, uint32_t q) {
    (void)c, compte(xy, n, q);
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
    g_i = (Instruments){.genre = ARWING, .bouclier = 0.82f, .points = 209, .laser = 1, .bombes = 3, .anneaux = 2, .abattus = 47, .charge = 0.35f, .energie = 0.7f, .equipier = {{1, 0.9f}, {1, 0.45f}, {1, 0.2f}},
                        .portee = 9000, .vie = -1, .partie = -1, .ralenti = 1, .reserve = 0.8f, .t = 3.1f, .age = 5, .permis = 1};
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
        g_i.bouclier = 0.22f, g_i.points = 56, g_i.froid = 1, g_i.aile[0] = 2, g_i.aile[1] = 1, g_i.ralenti = 2, g_i.reserve = 0.4f, g_i.surchauffe = 1, g_i.laser = 0, g_i.bombes = 0, g_i.charge = 0.9f, g_i.touche = 0.4f;
        g_i.bord = 1;
        static const float coins[4][2] = {{0.75f, 0.5f}, {-1.1f, 0.5f}, {-1.1f, -1.4f}, {0.75f, -1.4f}};
        memcpy(g_i.coin, coins, sizeof coins);
        strcpy(g_i.quoi, "BOSS");
        for (int k = 0; k < 7; k++) boite(&g_i.fil[k], v3(tirage(-0.6f, 0.6f), tirage(-0.5f, 0.5f), tirage(-0.5f, 0.5f)), v3(tirage(0.1f, 0.35f), tirage(0.1f, 0.3f), tirage(0.1f, 0.3f)), 0.5f, -0.2f, k == 2);
        g_i.nfils = 7;
    }
    if (n == 3) g_i.cherche = 1, g_i.pousse = 1, g_i.laser = 2, g_i.renfort = 1, g_i.points = 383, g_i.bouclier = 1, g_i.bombes = 9, g_i.equipier[1].la = -1, g_i.equipier[1].vie = 0, g_i.equipier[2].la = 0, g_i.charge = 0.6f;
}

// Un tableau de bord schématique, d'après les mesures du modèle : la casquette, la planche, les montants
static void face(const SarHudCanvas *c, const Vue *v, const V3 *p, int n, uint32_t q) {
    float s[2 * 12];
    for (int k = 0; k < n; k++)
        if (!vers_image(c, v, p[k], s + 2 * k)) return;
    c->fill(c, s, n, q);
}
static void decor(const SarHudCanvas *c, const Vue *v) {
    const V3 capot[4] = {{-8.9f, -7, 15.2f}, {-8.9f, 7, 15.2f}, {-7.6f, 7, 14.5f}, {-7.6f, -7, 14.5f}}, planche[4] = {{-7.6f, -7, 14.5f}, {-7.6f, 7, 14.5f}, {-1.5f, 7, 12.9f}, {-1.5f, -7, 12.9f}};
    if (!v->corps) face(c, v, planche, 4, 0xFF2A2622u), face(c, v, capot, 4, 0xFF46403Au);
    for (int e = 0; e < 3; e++) face(c, v, kEcrans[v->corps][e].coin, 4, 0xFF101010u);
}
static void image(const char *nom, float l, float h, const Vue *v) {
    SarHudCanvas c = {.size = sizeof c, .width = l, .height = h, .scale = h / 1080, .dt = 0.006f, .polyline = d_ligne, .fill = d_plein};
    if (g_dossier) {
        char chemin[512];
        snprintf(chemin, sizeof chemin, "%s/%s.svg", g_dossier, nom);
        g_svg = fopen(chemin, "w");
        fprintf(g_svg, "<svg xmlns='http://www.w3.org/2000/svg' width='%.0f' height='%.0f' viewBox='0 0 %.0f %.0f'>\n<defs><linearGradient id='c' x1='0' x2='0' y1='0' y2='1'><stop offset='0' stop-color='#2a4a78'/><stop offset='.7' stop-color='#9fb6c8'/></linearGradient></defs><rect width='100%%' height='100%%' fill='url(#c)'/>\n", l, h, l, h);
    }
    decor(&c, v);
    g_formes = g_points = 0, g_somme = 0;
    tableau_dessiner(&c, &g_i, v, 1, 1, 1);
    if (g_dossier) printf("%s : %d formes, %d points\n", nom, g_formes, g_points);
    VOIR(g_formes < 760 && g_points < 9000, "%s : %d formes, %d points", nom, g_formes, g_points);
    if (g_svg) fprintf(g_svg, "</svg>\n"), fclose(g_svg), g_svg = NULL;
}

// Des places calculées à part, d'après les sommets du modèle et la caméra du jeu : de 0 à 1 dans l'image
static void essai_places(void) {
    static const struct { Q4 q; float l, h; int e, coin; float x, y; } k[] = {   // y < 0 : non vérifié
        {{0, 0, 0, 1}, 16, 9, 1, 0, 0.45875f, 0.86638f}, {{0, 0, 0, 1}, 16, 9, 1, 2, 0.54285f, 0.95826f},
        {{0, 0, 0, 1}, 16, 9, 2, 0, 0.85046f, 0.87668f}, {{0, 0, 0, 1}, 16, 9, 2, 1, 1.06051f, 0.96845f}, {{0, 0, 0, 1}, 16, 9, 2, 2, 1.04593f, 1.14940f}, {{0, 0, 0, 1}, 16, 9, 2, 3, 0.83163f, 1.01782f},
        {{0, 0, 0, 1}, 16, 9, 0, 1, 0.14954f, 0.87668f}, {{0.0871557f, 0, 0, 0.9961947f}, 16, 9, 1, 0, 0.49517f, 0.87355f}, {{0, 0.0174524f, 0, 0.9998477f}, 16, 9, 1, 0, 0.45916f, 0.82083f},
        {{0, 0, 0.0174524f, 0.9998477f}, 16, 9, 1, 0, 0.43490f, 0.86738f}, {{0, 0, 0, 1}, 43, 18, 1, 0, 0.46930f, -1}, {{0, 0, 0, 1}, 43, 18, 2, 0, 0.76081f, 0.87668f}};
    for (size_t i = 0; i < sizeof k / sizeof *k; i++) {
        const SarHudCanvas c = {.width = k[i].l * 80, .height = k[i].h * 80};
        Vue v = kVueDuJeu;
        float s[2];
        v.q = k[i].q;
        const int ok = vers_image(&c, &v, kEcrans[0][k[i].e].coin[k[i].coin], s);
        VOIR(ok && fabsf(s[0] / c.width - k[i].x) < 2e-4f && (k[i].y < 0 || fabsf(s[1] / c.height - k[i].y) < 2e-4f), "place %d : (%f, %f)", (int)i, s[0] / c.width, s[1] / c.height);
    }
    // l'intérieur des cinématiques, remonté de 1,8 : ses écrans de côté tombent sur ceux du cockpit
    const SarHudCanvas c = {.width = 1920, .height = 1080};
    const Vue corps = {{0, 0, 0, 1}, 45, {1, 0, 1.8f}, 1};
    for (int e = 0; e < 3; e += 2)
        for (int n = 0; n < 4; n++) {
            float a[2], b[2];
            VOIR(vers_image(&c, &kVueDuJeu, kEcrans[0][e].coin[n], a) && vers_image(&c, &corps, kEcrans[1][e].coin[n], b) && fabsf(a[0] - b[0]) < 1 && fabsf(a[1] - b[1]) < 1.5f, "l'autre intérieur : %d %d", e, n);
        }
}

// Le bas du viseur reste au-dessus des voyants des bombes, dans les deux intérieurs et à toutes les hauteurs du tableau de bord.
// Vu en vol, tableau remonté de 0,9 : leur boîtier commence à -0,355 dans le cockpit du jeu, à -0,222 dans celui des cinématiques.
static void essai_viseur(void) {
    const SarHudCanvas c = {.width = 1920, .height = 1080};
    for (int corps = 0; corps < 2; corps++)
        for (int k = 0; k <= 20; k++) {
            const Vue v = {{0, 0, 0, 1}, 45, {1, 0, 0.1f * (float)k + 1.3f * (float)corps}, corps};
            float s[2];
            const int ok = vers_image(&c, &v, v3(-6.7f, 3.08f, corps ? 14.49f : 15.23f), s);
            const float voyants = 1 - s[1] / (c.height / 2), bas = bas_du_viseur(&v);
            VOIR(ok && bas >= -0.34f && bas < 0 && (bas > voyants || voyants > -0.06f), "viseur %d %d : %f, voyants %f", corps, k, bas, voyants);
            if (k == 9) VOIR(fabsf(voyants - (corps ? -0.222f : -0.355f)) < 0.006f, "voyants %d : %f", corps, voyants);
            if (k <= 9 && !corps) VOIR(bas < -0.339f, "à sa place d'avant : %f", bas);
        }
}

int main(int n, char **a) {
    g_dossier = n > 1 ? a[1] : NULL;
    essai_places();
    essai_viseur();
    static const struct { const char *nom; float l, h; } vues[] = {{"large", 3440, 1440}, {"tele", 3840, 2160}, {"deck", 1280, 720}};   // (le Deck : l'image du jeu y est en 16:9)
    static const Vue places[] = {{{0, 0, 0, 1}, 45, {1, 0, 0}, 0}, {{0, 0, 0, 1}, 45, {1, 0, 0.9f}, 0}, {{0, 0, 0, 1}, 45, {1, 0, 1.3f}, 0}, {{0, 0, 0, 1}, 45, {1, 0, 2.2f}, 1}};
    static const char *const noms[] = {"jeu", "remonte", "haut", "corps"};
    for (int k = 0; k < 3; k++)
        for (int v = 0; v < 4; v++)
            for (int s = 0; s < 4; s++) {
                char nom[64];
                snprintf(nom, sizeof nom, "%s_%s_%d", vues[k].nom, noms[v], s);
                scene(s), image(nom, vues[k].l, vues[k].h, &places[v]);
                VOIR(g_formes > 130, "%s : %d formes", nom, g_formes);
            }
    // chaque valeur que promettent les options se voit, quelles que soient l'image et la hauteur
    const char *dossier = g_dossier;
    g_dossier = NULL;
    for (int k = 0; k < 3; k++)
        for (int v = 0; v < 4; v++) {
            uint32_t sommes[16];
            for (int s = 0; s < 16; s++) {
                scene(1);
                if (s == 1) g_i.anneaux = 1;
                if (s == 2) g_i.abattus = 48;
                if (s == 3) g_i.bombes = 2;
                if (s == 4) g_i.laser = 2;
                if (s == 5) g_i.bouclier = 0.7f, g_i.points = 178;
                if (s == 6) g_i.energie = 0.3f;
                if (s == 7) g_i.charge = 0.9f;
                if (s == 8) g_i.aile[0] = 2;
                if (s == 9) g_i.equipier[1].la = 0;
                if (s == 10) g_i.equipier[1].la = -1;
                if (s == 11) g_i.vie = 0.2f;
                if (s == 12) g_i.dist = 5000;
                if (s == 13) g_i.seul = 1;
                if (s == 14) g_i.surchauffe = g_i.froid = 1;
                if (s == 15) g_i.aile[1] = 1;
                image("valeurs", vues[k].l, vues[k].h, &places[v]);
                sommes[s] = g_somme;
                for (int j = 0; j < s; j++) VOIR(sommes[j] != sommes[s], "%s %s : %d et %d se ressemblent", vues[k].nom, noms[v], j, s);
            }
        }
    g_dossier = dossier;
    // de travers, sorti de l'image, l'œil dans l'écran : rien de tout cela ne doit sortir des bornes
    g_dossier = NULL;
    for (int k = 0; k < 4000; k++) {
        Q4 q = {tirage(-1, 1), tirage(-1, 1), tirage(-1, 1), tirage(-1, 1)};
        const float r = k % 2 ? 0.1f : 1, m = 1 / sqrtf(r * r * (q.x * q.x + q.y * q.y + q.z * q.z) + q.w * q.w + 1e-6f);
        const Vue v = {{q.x * r * m, q.y * r * m, q.z * r * m, q.w * m}, tirage(20, 100), {1, tirage(-1, 1), tirage(0, 3)}, k & 1};
        scene(k & 3);
        const int ls[] = {3440, 1920, 1280, 2560}, hs[] = {1440, 1080, 720, 1600};
        image("travers", (float)ls[k >> 2 & 3], (float)hs[k >> 2 & 3], &v);
    }
    printf("%d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
