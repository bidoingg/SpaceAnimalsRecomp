// essai_casse.c : les parties à casser, contre le faux jeu d'essai_jeu.c et un faux vaisseau de Star Wolf : ce que le joueur peut
// choisir, à quelle partie comptent ses tirs, ce qu'une aile cassée empêche, la fumée, et les marques.
// Le faux vaisseau suit ce que l'on a lu du script « wolf » (tick, 0x2bb03c0) : il ne prouve pas que le vrai fait de même.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_casse essai_casse.c -lm
//   ASAN_OPTIONS=detect_leaks=0 ./essai_casse [dossier où écrire des images de l'écran, en .ppm]
#define main essai_jeu_main
#include "essai_jeu.c"
#undef main

static const Mains kTenu = {.boutons = B(SAR_PAD_ZL)};
static uint8_t *g_aide_o;                     // enemy_helper_singleton
static int g_fumees, g_refus_fumee;           // combien de fumées demandées ; le jeu n'en crée pas
static int g_tonneaux, g_loopings, g_demis;   // les figures commencées
static int g_aide_apres;                      // le compteur du jeu avance après les vaisseaux, plutôt qu'avant
typedef struct { uint8_t *o, *transf; int ent, duree; } Loup;
static Loup g_loups[8];
static int g_nloups;

static Loup *loup(V3 p, int p_no) {
    Loup *l = &g_loups[g_nloups++];
    static const uint32_t base[] = {0x870ae048, 0x8ed78914, 0x8bea816f};
    l->o = ennemi(TYPE_LOUP, "wolf.vscript", p, 0), l->duree = 0;
    EC(l->o, uint64_t) = adr(type_de(TYPE_LOUP, "wolf.vscript", 3, base));
    l->ent = entite_n(EC(fiche(l->o) + 8, uint64_t));
    l->transf = composant(l->ent, type_de(0x92f13f94, "transform", 0, NULL));
    refer(l->o + 0xf8, l->transf), refer(l->o + 0x128, g_etat_o), refer(l->o + 0x188, g_aide_o);
    EC(l->o + 0x344, int32_t) = p_no, EC(l->o + 0x510, int32_t) = 100;
    EC(l->o + 0x490, float) = EC(l->o + 0x494, float) = 2;
    EC(l->o + 0x32c, int32_t) = 50;
    return l;
}
static uint8_t *g_trainees[16];               // les fumées du jeu
static int g_ntrainees, g_retard_fumee;
static void ciel(void) {   // un niveau neuf, le verrou et le ralenti prêts
    remettre();
    g_ntrainees = g_retard_fumee = g_nloups = g_fumees = g_refus_fumee = g_tonneaux = g_loopings = g_demis = g_aide_apres = 0;
    atomic_store(&g_autre_ms, 0);
    g_vitesse = 0;
    g_aide_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(9, "enemy_helper_singleton", 0, NULL));
    regler(R_VERROU, 1), regler(R_RALENTI, 1), regler(R_DUREE, 6), regler(R_CASSE, 1), regler(R_SUIVI, 0), regler(R_PARTIES, 1);
}

// Ce que le jeu fait dans l'étape d'un loup, d'après les notes
static Loup *g_ce_loup;
static void original_loup(SarCpu *c) {
    uint8_t *o = g_ce_loup->o;
#define I(k) EC(o + (k), int32_t)
    VOIR(EC(g_vm + 0x18, uint64_t) == adr(o), "l'instance courante");
    if (I(0x3c) != 2) return;
    // esquives : un tir qui arrive ; le verrou du jeu ; puis la figure demandée commence
    if (I(0x4fc)) {
        if (!I(0x4f8) && I(0x5c) <= 6) I(0x4f8) = rand() & 1 ? 7 : 10;
        I(0x4fc) = 0;
    }
    if (EC(g_etat_o + 0xe8, uint64_t) == fiche(o) && g_etat_o[0xf8] == 0x12 && I(0x5c) <= 6 && !(EC(g_aide_o + 0x94, int32_t) & 31)) I(0x4f8) = 10;
    if (I(0x4f8) && I(0x5c) <= 6) {
        I(0x5c) = I(0x4f8), g_ce_loup->duree = 12;
        if (I(0x5c) == 10) g_tonneaux++;
        else if (I(0x5c) == 7) g_loopings++;
        else g_demis++;
    }
    I(0x4f8) = 0;
    if (I(0x5c) >= 7 && I(0x5c) <= 10 && --g_ce_loup->duree <= 0) I(0x5c) = 0;
    // l'écart en tonneau, quand son compte arrive à 0
    if (I(0x32c) == 0) g_tonneaux++, I(0x32c) = 60;
    else I(0x32c)--;
    float *v = &EC(o + 0x490, float);
    const float but = EC(o + 0x494, float);
    *v += borne(but - *v, -0.1f, 0.1f);
    // les coups
    if (I(0x60)) {
        const int fort = I(0x60) > 1 || (I(0x70) >= 3 && I(0x70) <= 8);
        if (fort) I(0x68) = 10;
        if (I(0x6c) != 105 && I(0x6c) != 111 && I(0x5c) != 10 && I(0x4bc) <= 0) I(0x348) -= I(0x68);   // rien pendant un tonneau, ni sous son bouclier
        if (I(0x348) <= 0) I(0x348) = 0, I(0x3c) = 3;
    }
    I(0x60) = 0;
#undef I
    for (int i = 0; i < 31; i++) c->x[i] = 0xbeef0000u + (uint64_t)i;   // ses registres à lui, que l'appelant peut lire
}
static void etape_loup(Loup *l) {
    SarCpu c;
    for (int i = 0; i < 31; i++) c.x[i] = 0xaaaa0000u + (uint64_t)i;
    c.x[0] = adr(&g_ctx), c.x[1] = 0, c.sp = 0, c.pc = fonction(F_LOUP);
    EC(g_vm + 0x18, uint64_t) = adr(l->o);
    g_ce_loup = l, g_origine = original_loup;
    const SarCpu avant = c;
    const int vit = EC(l->o + 0x3c, int32_t) == 2;
    int trouve = 0;
    for (int i = 0; i < g_nrempl && !trouve; i++)
        if (g_rempl[i].adresse == c.pc) trouve = 1, g_rempl[i].fn(&c);
    VOIR(trouve, "wolf n'est pas remplacé");
    for (int k = 0; k < 31; k++) VOIR(g_avant_original.x[k] == avant.x[k], "x%d perdu avant l'original", k);
    for (int k = 0; k < 31 && vit; k++) VOIR(c.x[k] == 0xbeef0000u + (uint64_t)k, "x%d perdu après l'original", k);
}
// Les fumées du jeu : begin_smoke_trail, et leur étape
static int appel_casse(SarCpu *c, uint64_t f) {
    if (f != kFonctions[F_FUMEE].adresse) return 0;
    VOIR(EC(c->x[0], uint64_t) == adr(g_vm) && EC(g_vm + 0x18, uint64_t) == adr(g_ce_loup->o), "begin_smoke_trail : ses arguments");
    g_fumees++;
    if (g_refus_fumee) return 1;
    const int e = nouvelle_entite(g_pose[g_ce_loup->ent].p);
    uint8_t *t = composant(e, type_de(TYPE_TRAINEE, "enemy_smoke_trail.vscript", 0, NULL)), *tr = composant(e, type_de(0x92f13f94, "transform", 0, NULL));
    refer(t + 0x40, g_ce_loup->transf), refer(t + 0x58, tr);
    if (g_retard_fumee) EC(fiche(t) + 0x44, int32_t) = 0;   // pas encore visible d'une requête
    g_trainees[g_ntrainees++ & 15] = t;
    return 1;
}
static uint8_t *place_fumee(const uint8_t *t) { return (uint8_t *)(uintptr_t)EC(EC(t + 0x58, uint64_t), uint64_t); }
static void etape_fumees(void) {
    for (int i = 0; i < g_ntrainees && i < 16; i++) {
        uint8_t *t = g_trainees[i];
        if (g_retard_fumee && EC(fiche(t) + 0x44, int32_t) == 0 && !t[0x80]) { if (--g_retard_fumee == 0) EC(fiche(t) + 0x44, int32_t) = -1; continue; }
        if (t[0x80]) continue;
        const uint64_t suit = EC(t + 0x40, uint64_t);
        if (suit) memcpy(place_fumee(t) + 0x200, &g_pose[entite_n(EC(suit + 8, uint64_t))].p, 12);
        else EC(t + 0x38, float) += 1 / 30.0f;
        if (EC(t + 0x38, float) > 1.4f) t[0x80] = 1, EC(fiche(t) + 0x44, int32_t) = 0;   // il se détruit
    }
}
static void etapes(int n, Mains m) {   // n étapes des ennemis (30 par seconde du jeu)
    for (int i = 0; i < n; i++) {
        if (!g_aide_apres) EC(g_aide_o + 0x94, int32_t)++;
        for (int j = 0; j < g_nloups; j++) etape_loup(&g_loups[j]);
        if (g_aide_apres) EC(g_aide_o + 0x94, int32_t)++;
        etape_fumees();
        passer(33, m);
    }
}
static void toucher(Loup *l, int de, int tir, int hitp) {
    EC(l->o + 0x60, int32_t) = 1, EC(l->o + 0x6c, int32_t) = de, EC(l->o + 0x70, int32_t) = tir, EC(l->o + 0x68, int32_t) = hitp;
}
static int vie(const Loup *l) { return EC(l->o + 0x348, int32_t); }
static void ralentir(void) { passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(300, kTenu); }
static void coup_de_stick(int sens) { passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = sens * 30000}), passer(80, kTenu); }
static Marques marques(void) { Marques m; LIRE(m, g_marques); return m; }
static uint8_t g_ref[HAUT][LARGE][3];
static void peindre_sans(void) { const int r = reglage(R_CASSE); regler(R_CASSE, 0), peindre("casse-sans"), regler(R_CASSE, r); memcpy(g_ref, g_pix, sizeof g_ref); }
// Ce que les marques ajoutent entre ces deux points : 1 rouge, 2 jaune, 0 rien. À appeler après peindre_sans() puis peindre().
static int teinte(const Suite *s, const Suite *t) {
    const Endroit e = suite_lire(s, g_ns), f = suite_lire(t, g_ns);
    const int x = (int)((e.x + f.x) / 2 * LARGE), y = (int)((e.y + f.y) / 2 * HAUT);
    if (!e.dedans || !f.dedans || x < 0 || x >= LARGE || y < 0 || y >= HAUT) return -1;
    const int r = g_pix[y][x][0] - g_ref[y][x][0], v = g_pix[y][x][1] - g_ref[y][x][1], b = g_pix[y][x][2] - g_ref[y][x][2];
    return r > 40 ? v - b > 25 ? 2 : 1 : 0;   // (leur contour noir assombrit tout un peu)
}
static Blesse blesse(const Loup *l) { Blesse b; blesse_lire((Cle){fiche(l->o), EC(fiche(l->o) + 0x40, int32_t), -1}, &b); return b; }

// Éteint : le vaisseau est au jeu, et rien ne se montre
static void essai_eteinte(void) {
    ciel();
    regler(R_CASSE, 0);
    Loup *l = loup(v3(2500, 0, 0), 4);
    ralentir();
    VOIR(rec_vise() == fiche(l->o) && verrou().cle.partie == -1, "verrouillé en entier");
    coup_de_stick(1);
    VOIR(verrou().cle.partie == -1, "éteint : aucune partie à choisir");
    for (int i = 0; i < 4; i++) toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 60 && !marques().n && !g_fumees, "éteint : %d de vie, %d marques", vie(l), marques().n);
}

static void essai_ailes(void) {
    ciel();
    Loup *l = loup(v3(2500, 0, 0), 4);
    g_pose[l->ent].q = (Q4){0, 0, 1, 0};   // il va dans le même sens que le joueur : sa droite est à droite
    passer(300, kTenu);
    VOIR(rec_vise() == fiche(l->o) && verrou().cle.partie == -1 && !marques().n, "sans le ralenti : pas de marques (%d)", marques().n);
    coup_de_stick(1);
    VOIR(verrou().cle.partie == -1, "ni de partie à choisir");
    ralentir();
    VOIR(marques().n == 3 && verrou().cle.partie == -1, "au ralenti : %d marques ; le vaisseau entier d'abord : %d", marques().n, verrou().cle.partie);
    peindre_sans();
    const int sans = g_formes;
    peindre("casse-1-reacteurs");
    Marques m = marques();
    VOIR(g_formes > sans + 8, "les marques sont à l'écran : %d formes, %d sans elles", g_formes, sans);
    VOIR(m.m[0].genre == MARQUE_AILE && m.m[1].genre == MARQUE_AILE && m.m[2].genre == MARQUE_MOTEURS && !m.m[0].rouge && !m.m[1].rouge && m.m[2].rouge, "les ailes en jaune, les réacteurs en rouge");
    VOIR(m.m[0].s[1].b.x < m.m[0].s[0].b.x && m.m[0].s[0].b.x < m.m[2].s[0].b.x + 0.02f && m.m[1].s[0].b.x > m.m[0].s[0].b.x && m.m[1].s[1].b.x > m.m[1].s[0].b.x, "vu de derrière : la gauche à gauche, la droite à droite");
    VOIR(m.m[2].choisie && !m.m[0].choisie && !m.m[1].choisie, "le vaisseau entier : les réacteurs");
    coup_de_stick(1);
    VOIR(verrou().cle.partie == ZONE + 1, "à droite : l'aile droite (%d)", verrou().cle.partie);
    VOIR(fabsf(verrou().p.y + AILE_Y) < 0.1f && verrou().vie == 3, "au bon endroit : %f, %d coups", verrou().p.y, verrou().vie);
    VOIR(tirer(F_LASER, unitaire(v3(1, 0.05f, 0))) < 0.3f, "un tir part vers elle");
    m = marques();
    VOIR(m.m[1].choisie && !m.m[0].choisie && !m.m[2].choisie, "sa marque est celle qui bat");
    peindre("casse-2-droite");
    const V3 loin = g_pose[l->ent].p;
    g_pose[l->ent].p = v3(700, 60, 30), g_pose[l->ent].q = (Q4){0.38f * 0.25f, 0.2f, 0.95f, 0.1f}, passer(100, kTenu);
    peindre("casse-6-pres");
    // de près, elles sont juste sur le vaisseau : la couleur, à ces endroits
    g_pose[l->ent].p = v3(600, 180, 60), g_pose[l->ent].q = (Q4){0, 0, 1, 0}, passer(100, kTenu);
    peindre_sans(), peindre("casse-7-couleurs");
    m = marques();
    // il est à gauche, vu de derrière : ses réacteurs, plus près du joueur que ses ailes, sont plus à gauche encore
    VOIR(m.m[2].s[0].b.x < 0.5f * (m.m[0].s[0].b.x + m.m[1].s[0].b.x) - 0.002f, "les réacteurs sont à l'arrière : %f, les ailes à %f", m.m[2].s[0].b.x, 0.5f * (m.m[0].s[0].b.x + m.m[1].s[0].b.x));
    for (int i = 0; i < 2; i++) VOIR(teinte(&m.m[2].s[i], &m.m[2].s[i]) == 1, "à l'écran, les réacteurs sont rouges : %d", teinte(&m.m[2].s[i], &m.m[2].s[i]));
    for (int i = 0; i < 2; i++) VOIR(teinte(&m.m[i].s[0], &m.m[i].s[1]) == 2, "et les ailes jaunes : %d", teinte(&m.m[i].s[0], &m.m[i].s[1]));
    g_pose[l->ent].p = loin, g_pose[l->ent].q = (Q4){0, 0, 1, 0}, passer(100, kTenu);
    coup_de_stick(-1);
    VOIR(verrou().cle.partie == -1, "à gauche : le milieu (%d)", verrou().cle.partie);
    coup_de_stick(-1);
    VOIR(verrou().cle.partie == ZONE, "encore à gauche : l'aile gauche (%d)", verrou().cle.partie);
    // un tir chargé suit le vaisseau, comme sans partie : le verrou du jeu, puis la cible du tir
    EC(g_etat_o + 0xc4, float) = 1, passer(100, kTenu);
    VOIR(EC(g_combat_o + 0xe0, uint64_t) == fiche(l->o), "le verrou du jeu est mis sur le vaisseau");
    tirer(F_TIR_CHARGE, v3(1, 0, 0));
    VOIR(EC(g_tir[0].o, uint64_t) == fiche(l->o), "le tir chargé le suit");
    EC(g_etat_o + 0xc4, float) = 0, passer(100, kTenu);
    // le ralenti finit : celle qui est choisie le reste, l'autre s'en va
    passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(400, kTenu);
    VOIR(verrou().cle.partie == ZONE && !marques().n, "le ralenti fini : toujours l'aile gauche (%d), plus de marques", verrou().cle.partie);
    // trois coups la cassent ; ceux d'un autre, ou sur un autre vaisseau, ne comptent pas
    Loup *k = loup(v3(5000, 2500, 0), 5);
    toucher(l, 102, 0, 10), toucher(k, 1, 0, 10), etapes(1, kTenu);
    VOIR(!blesse(l).coups[0] && !blesse(k).coups[0] && !blesse(k).coups[1] && vie(l) == 90 && vie(k) == 90, "pas ses coups à lui");
    toucher(l, 1, 0, 10), etapes(1, kTenu), toucher(l, 1, 1, 10), etapes(1, kTenu);
    VOIR(blesse(l).coups[0] == 2 && !blesse(l).cassees && verrou().vie == 1 && vie(l) == 70, "deux coups : %d, il en reste %d, vie %d", blesse(l).coups[0], verrou().vie, vie(l));
    VOIR(EC(l->o + 0x490, float) == 2 && !g_fumees, "rien d'autre ne change encore");
    g_dernier_son = 0;
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(blesse(l).cassees == 1 && vie(l) == 60 && g_dernier_son == g_son_visee[SON_CASSE], "cassée : %d, vie %d", blesse(l).cassees, vie(l));
    VOIR(verrou().cle.partie == -1 && !verrou().perdu && rec_vise() == fiche(l->o), "le verrou passe tout de suite au vaisseau (%d, perdu %d)", verrou().cle.partie, verrou().perdu);
    VOIR(marques().n == 2 && marques().m[0].vue && !marques().m[1].vue, "un éclat sur l'aile, hors du ralenti aussi");
    peindre_sans();
    const int sans_eclat = g_formes;
    peindre("casse-3-eclat");
    VOIR(g_formes > sans_eclat, "à l'écran : %d formes, %d sans lui", g_formes, sans_eclat);
    VOIR(tirer(F_LASER, unitaire(v3(1, 0.05f, 0))) < 0.3f, "et les tirs partent toujours vers lui");
    etapes(12, kTenu);
    VOIR(rec_vise() == fiche(l->o) && verrou().cle.partie == -1, "le verrou revient au vaisseau : %d", verrou().cle.partie);
    VOIR(fabsf(EC(l->o + 0x490, float) - 1.2f) < 0.001f, "il vire à %f au lieu de 2", EC(l->o + 0x490, float));
    ralentir();
    VOIR(marques().n == 3 && marques().m[0].cassee && !marques().m[1].cassee, "ses marques : %d", marques().n);
    peindre("casse-4-une-aile");
    coup_de_stick(-1), coup_de_stick(-1);
    VOIR(verrou().cle.partie != ZONE, "une aile cassée ne se choisit plus");
    // l'autre, d'un seul tir chargé
    for (int i = 0; i < 4 && !(verrou().cle.partie == ZONE + 1 && rec_vise() == fiche(l->o)); i++) coup_de_stick(1);
    VOIR(verrou().cle.partie == ZONE + 1, "l'aile droite");
    toucher(l, 1, 4, 10), etapes(8, kTenu);
    VOIR(blesse(l).cassees == 3 && fabsf(EC(l->o + 0x490, float) - 0.72f) < 0.001f, "les deux : %d, il vire à %f", blesse(l).cassees, EC(l->o + 0x490, float));
    VOIR(g_fumees == 2, "%d fumées", g_fumees);
    regler(R_VIRAGE, 0), etapes(30, kTenu);
    VOIR(EC(l->o + 0x490, float) == 2, "réglage à 0 : il vire comme avant (%f)", EC(l->o + 0x490, float));
    EC(l->o + 0x494, float) = 1, etapes(3, kTenu);
    VOIR(fabsf(EC(l->o + 0x490, float) - 1.7f) < 0.001f, "et ralentit peu à peu, comme avant (%f)", EC(l->o + 0x490, float));
}

// Quels coups comptent, et combien ; sur chacun des quatre vaisseaux de l'équipe
static void essai_coups(void) {
    for (int p_no = 4; p_no <= 7; p_no++) {
        ciel();
        regler(R_CASSE, 2), regler(R_AILE, 8);
        Loup *l = loup(v3(2500, 0, 0), p_no);
        g_pose[l->ent].q = (Q4){0, 0, 1, 0};
        EC(l->o + 0x348, int32_t) = 1000, EC(l->o + 0x510, int32_t) = 1000;
        passer(300, kTenu), coup_de_stick(1);
        VOIR(verrou().cle.partie == ZONE + 1, "vaisseau %d : l'aile droite", p_no);
        int n = 0;
        for (int tir = 0; tir < 10; tir++) {   // 3 à 8 : un tir chargé, une bombe
            if (n >= 5) { Blesse b = blesse(l); b.coups[1] = n = 0; blesse_poser(&b); }
            toucher(l, 1, tir, 1), etapes(1, kTenu), n += tir >= 3 && tir <= 8 ? 3 : 1;
            VOIR(blesse(l).coups[1] == n && !blesse(l).coups[0], "vaisseau %d, tir %d : %d coups au lieu de %d", p_no, tir, blesse(l).coups[1], n);
        }
        // sans effet pour le jeu : pendant un tonneau, sous un bouclier
        n = blesse(l).coups[1];
        const int v = vie(l);
        EC(l->o + 0x5c, int32_t) = 10, l->duree = 5, toucher(l, 1, 0, 10), etapes(1, kTenu);
        EC(l->o + 0x5c, int32_t) = 0, EC(l->o + 0x4bc, int32_t) = 10, toucher(l, 1, 0, 10), etapes(1, kTenu);
        EC(l->o + 0x4bc, int32_t) = 0;
        VOIR(vie(l) == v && blesse(l).coups[1] == n, "un coup que le jeu ignore ne compte pas (%d, vie %d)", blesse(l).coups[1], vie(l));
        // une visée qui date : la pause, un chargement
        EC(g_aide_o + 0x94, int32_t)++, g_ns += 300000000, toucher(l, 1, 0, 10), etape_loup(l);
        VOIR(vie(l) == v - 10 && blesse(l).coups[1] == n, "une visée d'il y a 300 ms ne vaut plus (%d)", blesse(l).coups[1]);
        passer(100, kTenu);
        toucher(l, 1, 4, 10), etapes(1, kTenu), toucher(l, 1, 4, 10), etapes(1, kTenu), toucher(l, 1, 4, 10), etapes(6, kTenu);
        VOIR(blesse(l).cassees == 2 && g_fumees == 1 && EC(l->o + 0x490, float) < 1.3f, "vaisseau %d : son aile casse, il fume et vire moins", p_no);
        // à plusieurs, tout est laissé au jeu
        atomic_store(&g_autre_ms, g_ns / 1000000u);
        EC(l->o + 0x490, float) = 2, EC(l->o + 0x32c, int32_t) = 2, g_tonneaux = 0;
        etapes(4, kTenu);
        VOIR(EC(l->o + 0x490, float) == 2 && g_tonneaux == 1, "à plusieurs : laissé au jeu (%f, %d tonneau)", EC(l->o + 0x490, float), g_tonneaux);
        atomic_store(&g_autre_ms, 0);
        // abattu : plus rien n'y est écrit, et ses marques s'en vont tout de suite
        etapes(2, kTenu);
        VOIR(marques().n == 3, "encore là : %d marques", marques().n);
        EC(l->o + 0x3c, int32_t) = 3, EC(l->o + 0x4fc, int32_t) = 1, EC(l->o + 0x32c, int32_t) = 1;
        etapes(1, kTenu);
        VOIR(EC(l->o + 0x4fc, int32_t) == 1 && EC(l->o + 0x32c, int32_t) == 1 && !marques().n, "abattu : au jeu, sans marques (%d)", marques().n);
    }
}

// Verrou automatique : une aile choisie en tenant le bouton est rendue avec lui. Et la jauge d'une aile suit le réglage.
static void essai_lache(void) {
    for (int quand = 1; quand < 3; quand++)
        for (int cote = 0; cote < 4; cote++) {
            ciel();
            regler(R_VERROU, 3), regler(R_CASSE, quand);
            Loup *l = loup(v3(2500, 40 * (float)cote, 0), 5);
            g_pose[l->ent].q = (Q4){0, 0, 1, 0};
            passer(300, kRien);
            if (quand == 1) ralentir();
            coup_de_stick(1);
            VOIR(verrou().cle.partie == ZONE + 1, "tenu : l'aile droite (%d)", verrou().cle.partie);
            passer(200, kRien);
            VOIR(rec_vise() == fiche(l->o) && verrou().cle.partie == -1 && !verrou().perdu, "lâché : le vaisseau entier (%d)", verrou().cle.partie);
            for (int i = 0; i < 5; i++) toucher(l, 1, 0, 10), etapes(1, kRien);
            Vise s;
            LIRE(s, g_vise);
            VOIR(vie(l) == 50 && !blesse(l).coups[1] && fabsf(s.vie - 0.5f) < 0.001f, "sa jauge est celle du vaisseau : %f", s.vie);
            // de tout près, le verrou automatique ne prend pas une aile de lui-même
            g_pose[l->ent].p = v3(200, 30, 0), passer(400, kRien);
            VOIR(verrou().cle.partie < 0, "de tout près : le vaisseau aussi (%d)", verrou().cle.partie);
        }
    ciel();
    regler(R_CASSE, 2), regler(R_AILE, 8);
    loup(v3(2500, 0, 0), 4);
    passer(300, kTenu), coup_de_stick(1);
    Vise s;
    LIRE(s, g_vise);
    VOIR(zone(s.v.cle) && s.vie == 1, "une aile intacte : %f", s.vie);
    regler(R_AILE, 3), passer(100, kTenu);
    LIRE(s, g_vise);
    VOIR(zone(s.v.cle) && s.vie == 1, "le réglage baissé : toujours intacte (%f)", s.vie);
}

// Réacteurs : plus de dégâts, mais jamais le dernier point
static void essai_reacteurs(void) {
    ciel();
    Loup *l = loup(v3(2500, 0, 0), 6);
    passer(300, kTenu);
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 90, "sans marques : les dégâts du jeu (%d)", vie(l));
    ralentir(), regler(R_MOTEUR, 200);
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 70, "aux réacteurs : le double (%d)", vie(l));
    regler(R_MOTEUR, 100), toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 60, "réglage à 100 : %d", vie(l));
    regler(R_MOTEUR, 400), toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 20, "à 400 : %d", vie(l));
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 1 && EC(l->o + 0x3c, int32_t) == 2, "il lui en reste un : %d", vie(l));
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(EC(l->o + 0x3c, int32_t) == 3, "le jeu donne le dernier coup");
    etapes(10, kTenu);
    VOIR(!g_fumees && !blesse(l).cassees, "aucune aile n'est cassée");
    // verrouillé par le mod de lui-même : rien n'est choisi
    ciel();
    l = loup(v3(2500, 0, 0), 4);
    regler(R_VERROU, 3);
    passer(60, (Mains){.boutons = B(SAR_PAD_STICK_R)}), passer(300, kRien);
    toucher(l, 1, 0, 10), etapes(1, kRien);
    VOIR(rec_vise() == fiche(l->o) && vie(l) == 90 && !marques().n, "automatique : %d de vie, %d marques", vie(l), marques().n);
    // les autres vaisseaux du même script : Bill, Katt, un missile
    static const int autres[] = {1, 8, 9, 10, 100};
    for (int i = 0; i < 5; i++) {
        ciel();
        regler(R_CASSE, 2);
        l = loup(v3(2500, 0, 0), autres[i]);
        passer(200, kTenu);
        toucher(l, 1, 0, 10), etapes(1, kTenu);
        VOIR(vie(l) == 90 && !marques().n && verrou().cle.partie <= 0, "vaisseau %d : laissé au jeu", autres[i]);
    }
}

// Une aile cassée : ni tonneau ni looping, d'aucune façon ; le demi-tour reste
static void essai_figures(void) {
    for (int tour = 0; tour < 4; tour++) {
        const int casse = tour & 1;
        ciel();
        regler(R_CASSE, 2);
        Loup *l = loup(v3(2500, 0, 0), 4);
        passer(300, kTenu);
        if (casse) {
            Blesse b = blesse(l);
            b.cassees = 1, b.coups[0] = 3, b.vu = g_ns, b.vie = 100, b.quand[0] = g_ns;
            blesse_poser(&b);
        }
        g_aide_apres = tour >> 1;
        refer(g_etat_o + 0xe8, l->o);   // le verrou du jeu
        for (int i = 0; i < 400; i++) {
            if (i % 7 == 0) EC(l->o + 0x4fc, int32_t) = 1;
            if (i % 90 == 0) EC(l->o + 0x4f8, int32_t) = 10;
            if (i % 90 == 45) EC(l->o + 0x4f8, int32_t) = 7;
            etapes(1, kTenu);
            VOIR(EC(l->o + 0x5c, int32_t) != ETAT_VIDE, "l'état lui est rendu");
        }
        if (casse) VOIR(!g_tonneaux && !g_loopings, "aile cassée : %d tonneaux, %d loopings", g_tonneaux, g_loopings);
        else VOIR(g_tonneaux > 3 && g_loopings > 1, "intact : %d tonneaux, %d loopings", g_tonneaux, g_loopings);
        EC(g_etat_o + 0xe8, uint64_t) = 0;
        for (int i = 0; i < 40; i++) etapes(1, kTenu);
        EC(l->o + 0x5c, int32_t) = 0, EC(l->o + 0x4f8, int32_t) = 8, g_demis = 0;
        etapes(1, kTenu);
        VOIR(g_demis == 1, "un demi-tour se fait encore");
        if (!casse) continue;
        // un long demi-tour, quand le compte de ses écarts est au plus bas : aucun tonneau au milieu
        for (int k = 0; k < 4; k++) {
            etapes(70, kTenu);
            EC(l->o + 0x5c, int32_t) = 8, l->duree = 40;
            etapes(39, kTenu);
            VOIR(EC(l->o + 0x5c, int32_t) == 8 && !g_tonneaux, "un demi-tour de 40 étapes : %d tonneaux", g_tonneaux);
            etapes(5, kTenu);
        }
        // une figure déjà commencée se finit
        EC(l->o + 0x5c, int32_t) = 10, l->duree = 5;
        etapes(2, kTenu);
        VOIR(EC(l->o + 0x5c, int32_t) == 10, "un tonneau commencé continue");
        etapes(6, kTenu);
        VOIR(EC(l->o + 0x5c, int32_t) == 0, "et se finit");
        // l'option ôtée : il est rendu au jeu
        regler(R_CASSE, 0), g_loopings = g_tonneaux = 0;
        for (int i = 0; i < 6; i++) EC(l->o + 0x4fc, int32_t) = 1, etapes(20, kTenu);
        VOIR(g_loopings + g_tonneaux > 2, "option ôtée : il esquive de nouveau");
    }
}

static void essai_fumee(void) {
    for (int cas = 0; cas < 3; cas++) {   // vue tout de suite, plus tard, jamais
        ciel();
        g_retard_fumee = cas == 1 ? 5 : 0, g_refus_fumee = cas == 2;
        regler(R_CASSE, 2), regler(R_AILE, 1);
        Loup *l = loup(v3(2500, 0, 0), 4), *k = loup(v3(2500, 3000, 0), 7);
        g_pose[l->ent].q = (Q4){0, 0, 1, 0};
        // une fumée du jeu, d'un autre vaisseau : elle n'est pas à nous
        g_ce_loup = k;
        const int vraie = g_refus_fumee, tard = g_retard_fumee;
        g_refus_fumee = g_retard_fumee = 0;
        SarCpu c = {{0}};
        c.x[0] = adr(&g_ctx), EC(g_vm + 0x18, uint64_t) = adr(k->o);
        appel_casse(&c, kFonctions[F_FUMEE].adresse);
        g_refus_fumee = vraie, g_retard_fumee = tard, g_fumees = 0;
        passer(300, kTenu);
        for (int i = 0; i < 4 && verrou().cle.partie != ZONE + 1; i++) coup_de_stick(1);
        toucher(l, 1, 0, 10), etapes(12, kTenu);
        VOIR(blesse(l).cassees == 2 && g_fumees == 1, "une fumée demandée, une seule fois : %d", g_fumees);
        VOIR(EC(g_trainees[0] + 0x40, uint64_t) == fiche(k->transf), "celle de l'autre vaisseau n'est pas prise");
        if (cas == 2) {
            etapes(60, kTenu);
            VOIR(blesse(l).fumee[1].etat == FUMEE_PERDUE && g_fumees == 1, "jamais vue : il n'insiste pas");
            continue;
        }
        uint8_t *t = g_trainees[1];
        for (int i = 0; i < 90; i++) {   // trois secondes : elle ne s'éteint pas, et reste au bout de l'aile
            g_pose[l->ent].p = plus(g_pose[l->ent].p, v3(3, -4, 1));
            etapes(1, kTenu);
        }
        V3 p;
        memcpy(&p, place_fumee(t) + 0x200, 12);
        const V3 veut = plus(g_pose[l->ent].p, v3(-10, -56, 0));
        VOIR(!EC(t + 0x40, uint64_t) && t[0x50] == 0x12 && !t[0x80] && norme(moins(p, veut)) < 0.1f, "au bout de l'aile droite : à %f", norme(moins(p, veut)));
        // l'autre aile aussi : chacune la sienne
        for (int i = 0; i < 4 && verrou().cle.partie != ZONE; i++) coup_de_stick(-1);
        toucher(l, 1, 0, 10), etapes(20, kTenu);
        const Blesse deux = blesse(l);
        VOIR(deux.cassees == 3 && g_fumees == 2 && deux.fumee[0].etat == FUMEE_TENUE && deux.fumee[1].etat == FUMEE_TENUE && deux.fumee[0].cle.rec != deux.fumee[1].cle.rec, "les deux ailes : deux fumées");
        memcpy(&p, place_fumee(g_trainees[2]) + 0x200, 12);
        VOIR(norme(moins(p, plus(g_pose[l->ent].p, v3(-10, 56, 0)))) < 0.1f, "l'autre au bout de l'aile gauche");
        // l'option ôtée un moment : elles s'éteignent, puis reviennent
        regler(R_CASSE, 0), etapes(60, kTenu);
        VOIR(t[0x80], "l'option ôtée : elle s'éteint");
        regler(R_CASSE, 2), etapes(20, kTenu);
        VOIR(g_fumees == 4 && blesse(l).fumee[1].etat == FUMEE_TENUE, "remise : deux autres (%d)", g_fumees);
        t = g_trainees[g_ntrainees - 1];
        // mais pas sans fin
        for (int i = 0; i < 20; i++) {
            for (int j = 1; j < g_ntrainees && j < 16; j++) g_trainees[j][0x80] = 1, EC(fiche(g_trainees[j]) + 0x44, int32_t) = 0;
            etapes(10, kTenu);
        }
        VOIR(g_fumees == 16, "huit fois par aile, pas plus : %d", g_fumees);
        if (cas < 2) continue;
        // il meurt : la fumée est lâchée, et s'éteint
        EC(l->o + 0x3c, int32_t) = 3;
        etapes(50, kTenu);
        VOIR(t[0x80], "lâchée, elle s'éteint");
    }
    g_refus_fumee = g_retard_fumee = 0;
}

// Un vaisseau remis à neuf, un autre niveau : rien ne reste des coups d'avant
static void essai_neuf(void) {
    ciel();
    regler(R_CASSE, 2), regler(R_AILE, 1);
    Loup *l = loup(v3(2500, 0, 0), 4);
    passer(300, kTenu);
    coup_de_stick(1);
    toucher(l, 1, 0, 10), etapes(3, kTenu);
    VOIR(blesse(l).cassees, "une aile cassée");
    EC(l->o + 0x348, int32_t) = 100;
    etapes(3, kTenu);
    VOIR(!blesse(l).cassees && !blesse(l).coups[0] && !blesse(l).coups[1] && !blesse(l).fumee[1].etat, "remis à neuf : ses ailes aussi");
    // huit vaisseaux et plus : les plus vieux s'en vont, sans se mélanger
    memset(g_blesses, 0, sizeof g_blesses);
    for (int i = 0; i < 20; i++) {
        const Blesse b = {.cle = {0x100000u + 0x58u * (uint64_t)i, i, -1}, .vu = 1000 + (uint64_t)i, .vie = i};
        blesse_poser(&b);
    }
    Blesse b;
    VOIR(blesse_lire((Cle){0x100000u + 0x58u * 19, 19, -1}, &b) && b.vie == 19 && blesse_lire((Cle){0x100000u + 0x58u * 14, 14, -1}, &b) && b.vie == 14, "les derniers y sont");
    VOIR(!blesse_lire((Cle){0x100000u + 0x58u * 19, 18, -1}, &b) && !b.cassees && !b.vu, "une fiche resservie n'hérite de rien");
    memset(g_blesses, 0, sizeof g_blesses);
}

// Les boss : leurs parties ouvertes, rouges ou jaunes ; rien n'y est écrit
static void essai_marques_boss(void) {
    ciel();
    int e[6];
    uint8_t *o = granga(v3(4000, 0, -700), e);
    passer(300, kTenu);
    VOIR(!marques().n, "sans le ralenti : rien");
    ralentir();
    Marques m = marques();
    int rouges = 0, choisies = 0;
    for (int i = 0; i < m.n; i++) rouges += m.m[i].rouge, choisies += m.m[i].choisie;
    VOIR(m.n == 6 && rouges == 1 && choisies == 1, "%d parties, %d rouge, %d choisie", m.n, rouges, choisies);
    peindre("casse-5-boss");
    regler(R_CASSE, 2);
    static const uint8_t idx[] = {29, 26, 27, 28, 24, 25};
    *element_de(o, 1, idx[2]) = 0;   // une partie détruite
    passer(100, kTenu);
    VOIR(marques().n == 5, "détruite : plus de marque (%d)", marques().n);
    regler(R_PARTIES, 0), passer(50, kRien), passer(200, kTenu);
    VOIR(marques().n == 1, "le boss entier : une seule marque (%d)", marques().n);
    // un boss fermé : aucune marque, jusqu'à ce qu'il s'ouvre
    ciel();
    regler(R_CASSE, 2);
    uint8_t *k = ennemi(0xfe17d836, "kt_boss", v3(4500, 0, 300), 1), *b[8] = {0};
    int vies[4] = {100, 100, 100, 100};
    const float angles[4] = {0, 0, 0, 0}, ouvert = 40;
    for (int i = 0; i < 4; i++) b[i] = boite(nouvelle_entite(v3(4500, (float)(i - 1) * 500 - 250, 0)), i, v3(0, 0, 0), v3(100, 100, 30));
    liste_de(k, 0x3a0, 0, 8, 0x12, b), liste_de(k, 0x510, 1, 4, 1, vies), liste_de(k, 0x528, 2, 4, 4, angles);
    EC(k + 0x5c, int32_t) = 6;
    passer(300, kTenu);
    VOIR(rec_vise() == fiche(k) && !marques().n, "fermé : aucune marque");
    memcpy(element_de(k, 2, 3), &ouvert, 4), passer(100, kTenu);
    m = marques();
    VOIR(m.n == 1 && !m.m[0].rouge, "une trappe s'ouvre : jaune (%d)", m.n);
    // le porteur : ses trois soutes sont des ennemis à part, marquées ensemble ; puis la coque, qui le tue
    ciel();
    regler(R_CASSE, 2);
    uint8_t *p = ennemi(0x7af65d16, "carrier", v3(4000, 0, 200), 1), *soute[3];
    static const struct { uint16_t ref, angle; int no; } ou[3] = {{0x460, 0x40c, 0}, {0x478, 0x404, 2}, {0x490, 0x408, 2}};
    EC(p + 0x35c, int32_t) = 100, EC(p + 0xa0, float) = 1;
    for (int i = 0; i < 3; i++) {
        const V3 la = v3(4000, 300 * (float)(i - 1), 0);
        soute[i] = ennemi(0x404c1872, "bay", la, 1);
        EC(soute[i] + 0x35c, int32_t) = 60, EC(soute[i] + 0x5c, int32_t) = 0;
        uint8_t *bb[3] = {0};
        bb[ou[i].no] = boite(nouvelle_entite(la), ou[i].no, v3(0, 0, 0), v3(60, 60, 60));
        liste_de(soute[i], 0x3a0, 0, 3, 0x12, bb);
        refer(p + ou[i].ref, soute[i]), EC(p + ou[i].angle, float) = i < 2 ? 90 : 0;
    }
    passer(300, kTenu);
    m = marques();
    VOIR(m.n == 2 && !m.m[0].rouge && !m.m[1].rouge && m.m[0].choisie + m.m[1].choisie == 1, "deux soutes ouvertes : %d marques", m.n);
    EC(p + ou[2].angle, float) = 90, passer(100, kTenu), coup_de_stick(1);
    VOIR(marques().n == 3, "les trois : %d", marques().n);
    for (int i = 0; i < 3; i++) EC(soute[i] + 0x35c, int32_t) = 0;
    passer(700, kTenu);
    m = marques();
    VOIR(rec_vise() == fiche(p) && m.n == 1 && m.m[0].rouge, "les soutes détruites : la coque, en rouge (%d)", m.n);
    // rouge : ce qui porte sa vie dans cette phase
    static uint8_t x[0x800];
#define PHASE(champ, v, espece_, boite_, veut) do { EC(x + (champ), int32_t) = (v); VOIR(est_le_coeur(adr(x), espece_, boite_) == (veut), "rouge : %s, boîte %d, +%x à %d", #espece_, boite_, champ, v); } while (0)
    PHASE(0x3d4, 1, X_SPYBORG, 0, 0);
    PHASE(0x3d4, 2, X_SPYBORG, 0, 1);
    PHASE(0x5c, 1, X_GOLEMECH, 27, 0);
    PHASE(0x5c, 2, X_GOLEMECH, 27, 1);
    PHASE(0x5c, 2, X_GOLEMECH, 5, 0);
    EC(x + 0x3e4, int32_t) = 0;
    PHASE(0x3e0, 30, X_ANDROSS, 0, 0);
    PHASE(0x3e0, -1, X_ANDROSS, 1, 0);
    PHASE(0x3e4, -1, X_ANDROSS, 1, 1);
    PHASE(0x3e4, -1, X_ANDROSS, 2, 0);
    PHASE(0x3e0, 0, X_ANDROSS, 1, 0);
#undef PHASE
    static const struct { uint8_t x, boite, rouge; } coeurs[] = {{X_GRANGA, 0, 1}, {X_GRANGA, 3, 0}, {X_GORGON, 0, 1}, {X_GORGON, 4, 0}, {X_SHOGUN, 1, 1}, {X_SOUCOUPE, 3, 0}, {X_SOUCOUPE, 4, 1},
        {X_SARUMARINE, 0, 0}, {X_SARUMARINE, 2, 1}, {X_SARUMARINE, 5, 1}, {X_SARUMARINE, 3, 0}, {X_GORAS, 0, 0}, {X_GORAS, 85, 1}, {X_VULCAIN, 2, 0}, {X_VULCAIN, 8, 1}, {X_BACOON, 14, 0}, {X_BACOON, 18, 1},
        {X_CREUSEUR, 5, 1}, {X_BOLSE, 3, 1}, {X_CERVEAU, 1, 1}, {X_LOCOMOTIVE, 0, 1}, {X_WAGON, 1, 0}, {X_RIEN, 0, 0}};
    for (size_t i = 0; i < sizeof coeurs / sizeof *coeurs; i++) VOIR(est_le_coeur(adr(x), coeurs[i].x, coeurs[i].boite) == coeurs[i].rouge, "rouge : espèce %d, boîte %d", coeurs[i].x, coeurs[i].boite);
    // un ennemi ordinaire n'a pas de marques
    ciel();
    regler(R_CASSE, 2);
    motif(v3(3000, 100, 0), 1, 1), passer(300, kTenu);
    VOIR(rec_vise() && !marques().n, "un chasseur ordinaire : rien");
}

// N'importe quoi dans la mémoire des vaisseaux : ni plantage, ni forme folle à l'écran
static void essai_bruit_casse(void) {
    srand(5);
    for (int tour = 0; tour < 120; tour++) {
        ciel();
        g_refus_fumee = rand() % 4 == 0, g_retard_fumee = rand() % 3 ? 0 : rand() % 50;
        regler(R_VERROU, 1 + rand() % 3), regler(R_CASSE, rand() % 3), regler(R_AILE, rand() % 9), regler(R_MOTEUR, rand() % 401), regler(R_VIRAGE, rand() % 81);
        for (int i = 0; i < 6; i++) {
            Loup *l = loup(v3((float)(rand() % 6000) - 500, (float)(rand() % 3000 - 1500), (float)(rand() % 900 - 450)), rand() % 5 ? 4 + rand() % 4 : rand() % 12);
            const V3 axe = unitaire(v3((float)(rand() % 21 - 10), (float)(rand() % 21 - 10), 1));
            const float a = (float)(rand() % 628) / 200;
            g_pose[l->ent].q = (Q4){axe.x * sinf(a), axe.y * sinf(a), axe.z * sinf(a), cosf(a)};
            for (int k = 0x4a4; k < 0x4f0; k += 4)
                if (rand() % 5 == 0) EC(l->o + k, uint32_t) = rand() & 1 ? (uint32_t)rand() % 60 : (uint32_t)rand() * 7919u;
            if (rand() % 12 == 0) g_pose[l->ent].p.x = NAN;
            if (rand() % 12 == 0) g_pose[l->ent].s = v3(0, NAN, 1e9f);
            if (rand() % 12 == 0) EC(l->o + 0xf8, uint64_t) = 0;
            if (rand() % 12 == 0) EC(l->o + 0x128, uint64_t) = 0;
            if (rand() % 12 == 0) l->o[0x198] = 0;
        }
        for (int k = 0; k < 60; k++) {
            Loup *l = &g_loups[rand() % g_nloups];
            if (rand() % 3) toucher(l, rand() % 4 ? 1 : rand() % 120, rand() % 10, rand() % 12);
            if (rand() % 9 == 0) EC(l->o + 0x4fc, int32_t) = 1;
            if (rand() % 9 == 0) refer(g_etat_o + 0xe8, l->o);
            if (rand() % 60 == 0) EC(fiche(l->o) + 0x44, int32_t) = 0;   // il disparaît
            g_pause = rand() % 15 == 0;
            etapes(1, (Mains){.boutons = B(SAR_PAD_ZL) | (rand() % 6 ? 0 : B(SAR_PAD_STICK_R)), .rx = rand() % 4 ? 0 : rand() % 65535 - 32767});
            for (int j = 0; j < g_nloups; j++) VOIR(EC(g_loups[j].o + 0x5c, int32_t) != ETAT_VIDE && EC(g_loups[j].o + 0x348, int32_t) >= 0, "état ou vie impossibles");
            if (k % 12 == 0) peindre("casse-bruit");
        }
    }
    g_pause = 0;
}

int main(int n, char **v) {
    g_dossier = n > 1 ? v[1] : NULL;
    g_suivre = 0;   // comme il est construit pour jouer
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
    g_ctx = adr(g_vm), g_autre_appel = appel_casse;
    const char *message = NULL;
    // une fonction qui n'est pas celle attendue, ou un texte : seuls les vaisseaux, ou leur fumée, sont retirés
    g_mem[kFonctions[F_LOUP].adresse] ^= 1;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && !g_loup_sur && !g_fumee_sure, "autre version : %d %d %d", g_vise_sure, g_loup_sur, g_fumee_sure);
    g_mem[kFonctions[F_LOUP].adresse] ^= 1, g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_loup_sur && !g_fumee_sure, "sans le nom de la fumée : %d %d", g_loup_sur, g_fumee_sure);
    strcpy((char *)g_mem + NOM_TRAINEE, "enemy_smoke_trail.vscript"), g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_loup_sur && g_fumee_sure, "chargé : %d %d", g_loup_sur, g_fumee_sure);
    VOIR(!reglage(R_CASSE), "éteint au départ");

    essai_eteinte();
    essai_ailes();
    essai_coups();
    essai_lache();
    essai_reacteurs();
    essai_figures();
    essai_fumee();
    essai_neuf();
    essai_marques_boss();
    essai_bruit_casse();
    printf("casse : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
