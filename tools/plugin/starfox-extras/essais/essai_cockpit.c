// essai_cockpit.c : la vue intérieure, contre le faux jeu d'essai_jeu.c : ce que les instruments lisent, et le suivi d'une cible
// de l'intérieur. (Les instruments eux-mêmes : essai_tableau.c.)
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_cockpit essai_cockpit.c -lm
//   ASAN_OPTIONS=detect_leaks=0 ./essai_cockpit
#define main essai_jeu_main
#include "essai_jeu.c"
#undef main

static void c_ligne(const SarHudCanvas *c, const float *xy, int n, int ferme, float e, uint32_t q) {
    (void)c, (void)ferme, (void)q;
    g_formes++, g_points += n;
    VOIR(isfinite(e) && n >= 2, "trait de %d points, épaisseur %f", n, e);
    for (int i = 0; i < 2 * n; i++) VOIR(isfinite(xy[i]) && fabsf(xy[i]) < 1e5f, "point à %f", xy[i]);
}
static void c_plein(const SarHudCanvas *c, const float *xy, int n, uint32_t q) { c_ligne(c, xy, n, 1, 1, q); }
static void c_rond(const SarHudCanvas *c, float x, float y, float r, float e, uint32_t q) { (void)c, (void)e, (void)q; g_formes++; VOIR(isfinite(x) && isfinite(y) && r > 0, "rond"); }
static void ecran(void) {   // une image, comptée
    static const float tailles[][2] = {{3440, 1440}, {3840, 2160}, {1280, 800}, {1920, 1080}};
    const float *t = tailles[rand() & 3];
    const SarHudCanvas c = {.size = sizeof c, .width = t[0], .height = t[1], .scale = t[1] / 1080, .dt = 0.006f, .fill = c_plein, .polyline = c_ligne, .circle = c_rond};
    g_formes = g_points = 0;
    if (g_montre_ms > 0) g_dessin(&c, NULL);
    VOIR(g_formes <= 1024 && g_points <= 16384, "%d formes, %d points", g_formes, g_points);
}
static Instruments instruments(void) { Instruments i; LIRE(i, g_cockpit.i); return i; }
static int neufs(void) { return frais(g_ns, g_cockpit.ns); }
static const Mains kTenu = {.boutons = B(SAR_PAD_ZL)};

static void dedans(void) {
    remettre();
    g_cockpit.ns = 0;
    regler(R_COCKPIT, 1), regler(R_VISEUR, 1), regler(R_VERROU, 1);
    EC(g_etat_o + 0x7c, int32_t) = 1;
    EC(g_etat_o + 0xa8, float) = 200, EC(g_etat_o + 0xac, float) = 150;
    EC(g_etat_o + 0x5c, int32_t) = 3, EC(g_etat_o + 0x64, int32_t) = 1, EC(g_etat_o + 0x68, int32_t) = 2, EC(g_etat_o + 0x6c, int32_t) = 47;
    g_vitesse = 0;
}

static void essai_valeurs(void) {
    dedans();
    regler(R_COCKPIT, 0), regler(R_VISEUR, 0);
    passer(200, kRien);
    VOIR(!neufs() && g_montre_ms == 0, "options éteintes : rien");
    regler(R_COCKPIT, 1);
    EC(g_etat_o + 0x7c, int32_t) = 0;
    passer(200, kRien);
    VOIR(!neufs(), "vu de l'extérieur : rien");
    EC(g_etat_o + 0x7c, int32_t) = 1;
    passer(100, kRien);
    Instruments i = instruments();
    VOIR(neufs() && fabsf(i.bouclier - 0.75f) < 0.001f && i.bombes == 3 && i.laser == 1 && i.anneaux == 2 && i.abattus == 47, "les valeurs du vaisseau : %f %d %d %d %d", i.bouclier, i.bombes, i.laser, i.anneaux, i.abattus);
    VOIR(i.touche == 0 && !i.verrou && i.nfils == 0, "au repos");
    ecran();
    VOIR(g_formes > 70, "les écrans sont dessinés : %d formes", g_formes);
    EC(g_etat_o + 0xac, float) = 100;
    passer(60, kRien);
    i = instruments();
    VOIR(i.touche > 0.7f && fabsf(i.bouclier - 0.5f) < 0.001f, "un choc se voit : %f", i.touche);
    passer(700, kRien);
    VOIR(instruments().touche == 0, "puis s'oublie");
    g_pause = 1;
    passer(500, kRien);
    ecran();
    VOIR(g_formes == 0, "en pause : rien (%d formes)", g_formes);
    g_pause = 0;
}

static void essai_radar(void) {
    dedans();
    motif(v3(3000, 0, 0), 1, 1);          // devant
    motif(v3(0, -3000, 300), 1, 1);       // à droite, au-dessus
    motif(v3(20000, 0, 0), 1, 1);         // trop loin
    motif(v3(2000, 0, 0), 40, 1);         // rien
    motif(v3(1000, 1000, 0), 43, 1);      // un équipier d'un niveau
    uint8_t *mort = motif(v3(500, 0, 0), 1, 1);
    EC(mort + 0x3c, int32_t) = 3;
    uint8_t *boss = ennemi(0x1c91c4bb, "boss", v3(8000, 2000, 0), 1);
    EC(boss + 0x35c, int32_t) = 100;
    passer(300, kRien);
    Instruments i = instruments();
    int n[8] = {0};
    for (int k = 0; k < i.nechos; k++) n[i.echo[k].genre & 7]++;
    VOIR(i.nechos == 4 && n[E_ENNEMI] == 2 && n[E_AMI] == 1 && n[E_BOSS] == 1, "quatre échos : %d (%d ennemis, %d amis, %d boss)", i.nechos, n[E_ENNEMI], n[E_AMI], n[E_BOSS]);
    int devant = 0, droite = 0, gauche = 0;
    for (int k = 0; k < i.nechos; k++) {
        const Echo *e = &i.echo[k];
        const float x = e->x * i.portee, y = e->y * i.portee, h = e->h * i.portee;
        devant |= fabsf(x) < 1 && fabsf(y - 3000) < 90, droite |= fabsf(x - 3000) < 1 && fabsf(y) < 90 && fabsf(h - 300) < 1;
        gauche |= e->genre == E_AMI && fabsf(x + 1000) < 1 && fabsf(y - 1000) < 90;
    }
    VOIR(devant && droite && gauche, "à leur place : %d %d %d", devant, droite, gauche);
    ecran();
    // la foule : les plus proches restent, la cible toujours
    for (int k = 0; k < 120; k++) motif(v3(1500 + 40 * (float)k, 2000, 0), 1, 1);
    uint8_t *loin = motif(v3(8600, 0, 0), 1, 1);
    passer(400, kTenu);
    i = instruments();
    n[E_CIBLE] = n[E_BOSS] = 0;
    for (int k = 0; k < i.nechos; k++) n[i.echo[k].genre & 7]++;
    VOIR(i.nechos == ECHOS_MAX && n[E_CIBLE] == 1 && n[E_BOSS] == 1, "la foule : %d échos, %d cible, %d boss", i.nechos, n[E_CIBLE], n[E_BOSS]);
    (void)loin;
}

static void essai_viseur(void) {
    dedans();
    regler(R_SUIVI, 0);
    int e[6];
    uint8_t *o = granga(v3(4000, 0, -700), e);
    passer(300, kTenu);
    Instruments i = instruments();
    VOIR(i.verrou && i.partie >= 0 && i.nfils == 6 && !strcmp(i.quoi, "GRANGA"), "Granga : %d boîtes, partie %d, « %s »", i.nfils, i.partie, i.quoi);
    int visees = 0;
    float max = 0;
    for (int k = 0; k < i.nfils; k++) {
        visees += i.fil[k].visee;
        for (int j = 0; j < 8; j++) max = fmaxf(max, norme(i.fil[k].coin[j]));
    }
    VOIR(visees == 1 && max <= 1.001f && max > 0.6f, "une seule visée (%d), dans le cadre (%f)", visees, max);
    VOIR(i.dist > 3000 && i.dist < 5000 && i.age > 0.1f, "sa distance %f, depuis %f s", i.dist, i.age);
    ecran();
    // une boîte au-dessus et à droite de l'ennemi doit l'être aussi dans le cadre
    dedans();
    regler(R_SUIVI, 0);
    uint8_t *a = motif(v3(3000, 0, 0), 1, 1);
    const int racine = entite_n(EC(fiche(a) + 8, uint64_t));
    boite(racine, 0, v3(0, 0, 0), v3(50, 50, 50));
    const int fils = nouvelle_entite(v3(3000, -200, 100));
    enfant(racine, fils), boite(fils, 1, v3(0, 0, 0), v3(20, 20, 20));
    passer(300, kTenu);
    i = instruments();
    VOIR(i.nfils == 2 && i.fil[1].coin[0].x > i.fil[0].coin[0].x && i.fil[1].coin[0].y > i.fil[0].coin[0].y, "deux boîtes, la petite en haut à droite : %d", i.nfils);
    VOIR(i.verrou && i.partie < 0 && !i.ferme, "un ennemi d'un seul morceau");
    passer(200, kRien);
    i = instruments();
    VOIR(!i.verrou && !i.nfils, "lâché");
    (void)o;
}

static void essai_bruit_cockpit(void) {
    static const uint32_t noms[] = {0x9d90bf26, 0x7af65d16, 0x5fdf9fb7, 0x56c12920, 0xfe17d836, 0x9c964784, 0x359e15aa, 0xceeaea46, 0x35e96fe3, 0x23925e14, 0x83314609, 0x870ae048, 0x80df952c, 0x0a51ade9, 0xd8224cd8, 0x77777777};
    srand(17);
    for (int tour = 0; tour < 120; tour++) {
        dedans();
        regler(R_VERROU, rand() % 4), regler(R_SUIVI, rand() % 101), regler(R_PARTIES, rand() & 1), regler(R_RALENTI, rand() % 3), regler(R_COCKPIT, rand() & 1), regler(R_VISEUR, rand() & 1), regler(R_SUIVI_COCKPIT, rand() & 1);
        for (int k = 0x5c; k < 0x240; k += 4)
            if (k != 0x7c && k != 0xdc && rand() % 12 == 0) EC(g_etat_o + k, uint32_t) = rand() & 1 ? (uint32_t)rand() % 60 : (uint32_t)rand() * 7919u;
        for (int i = 0; i < 25; i++) {
            const uint32_t nom = noms[(size_t)rand() % (sizeof noms / sizeof *noms)];
            const int boss = espece(adr(type_de(nom, "x", 1, kBase))) >= X_BOSS;
            uint8_t *o = ennemi(nom, "x", v3((float)(rand() % 9000), (float)(rand() % 4000 - 2000), (float)(rand() % 1000 - 500)), boss);
            const int ent = entite_n(EC(fiche(o) + 8, uint64_t));
            EC(o + 0xa0, float) = 1;
            for (int k = rand() % 9; k > 0 && g_nents < NB - 8 && g_ncomps < NB - 40; k--) {
                const int f = nouvelle_entite(v3((float)(rand() % 9000), 0, 0));
                enfant(ent, f), boite(f, k, rand() % 9 ? v3(0, 0, 0) : v3(NAN, 0, 0), rand() % 9 ? v3((float)(rand() % 200), 30, 30) : v3(1e9f, -5, INFINITY));
            }
            for (int k = 0x5c; k < 0xb00; k += 4)
                if ((k < 0x84 || k > 0xf4) && rand() % 6 == 0) EC(o + k, uint32_t) = rand() & 1 ? (uint32_t)rand() % 60 : (uint32_t)rand() * 7919u;
            if (rand() % 5 == 0) { float x[3] = {NAN, INFINITY, 1e30f}; memcpy(o + 0x84, x, 12); }
        }
        for (int k = 0; k < 20; k++) {
            if (rand() % 6 == 0) EC(g_etat_o + 0x7c, int32_t) ^= 1;
            passer(20, (Mains){.boutons = (uint64_t)rand() & 0xffff, .rx = rand() % 65535 - 32767});
            ecran();
        }
    }
}

int main(void) {
    g_mem = mmap(NULL, MAIN_TAILLE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    g_ents = calloc(NB, 0xb8), g_comps = calloc(NB, 0x58), g_liens = calloc(NB, 16), g_moteur = calloc(1, 0x200), g_appli = calloc(1, 0x2000), g_vm = calloc(1, 0x100);
    for (int f = 0; f < F_NB; f++) memcpy(g_mem + kFonctions[f].adresse, kFonctions[f].debut, 16);
    strcpy((char *)g_mem + TYPE_ENNEMI, "enemy_base.vscript"), strcpy((char *)g_mem + VARIABLE_VITESSE, "sim.speed_factor");
    strcpy((char *)g_mem + kProprietes[P_CIBLE].nom, "DBG_target"), strcpy((char *)g_mem + kProprietes[P_STICK].nom, "move_input");
    strcpy((char *)g_mem + kProprietes[P_STICK_AJUSTE].nom, "move_input_adjusted");
    uint8_t *h = calloc(1, 0x40);
    EC(g_mem + 0xf0ac058, uint64_t) = adr(g_moteur), EC(g_moteur + 0xd0, uint64_t) = adr(g_ents), EC(g_moteur + 0xd8, uint64_t) = adr(g_comps);
    EC(g_moteur + 0xe8, uint64_t) = adr(h), EC(h + 0x38, uint64_t) = adr(g_liens);
    EC(g_vm + 0x30, uint64_t) = adr(g_appli), EC(g_appli + 0xa20, uint64_t) = adr(calloc(1, 64));
    EC(g_appli + 0x147c, float) = 1 / 60.0f, EC(g_appli + 0x1484, float) = 1, EC(g_appli + 0x148c, float) = 1;
    g_ctx = adr(g_vm);
    const char *message = NULL;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure, "chargé : %d", g_vise_sure);
    VOIR(!reglage(R_COCKPIT) && !reglage(R_VISEUR) && !reglage(R_SUIVI_COCKPIT) && !reglage(R_INTERIEUR), "éteints au départ");

    essai_valeurs();
    essai_radar();
    essai_viseur();
    essai_bruit_cockpit();
    printf("cockpit : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
