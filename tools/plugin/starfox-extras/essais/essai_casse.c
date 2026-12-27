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
    g_ntrainees = g_retard_fumee = g_nloups = g_fumees = g_refus_fumee = g_tonneaux = g_loopings = g_demis = 0;
    g_vitesse = 0;
    g_aide_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(9, "enemy_helper_singleton", 0, NULL));
    regler(R_VERROU, 1), regler(R_RALENTI, 1), regler(R_DUREE, 6), regler(R_CASSE, 1), regler(R_SUIVI, 0);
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
        if (I(0x6c) != 105 && I(0x6c) != 111) I(0x348) -= I(0x68);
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
        EC(g_aide_o + 0x94, int32_t)++;
        for (int j = 0; j < g_nloups; j++) etape_loup(&g_loups[j]);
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
    peindre("casse-1-reacteurs");
    coup_de_stick(1);
    VOIR(verrou().cle.partie == ZONE + 1, "à droite : l'aile droite (%d)", verrou().cle.partie);
    VOIR(fabsf(verrou().p.y + AILE_Y) < 0.1f && verrou().vie == 3, "au bon endroit : %f, %d coups", verrou().p.y, verrou().vie);
    VOIR(tirer(F_LASER, unitaire(v3(1, 0.05f, 0))) < 0.3f, "un tir part vers elle");
    peindre("casse-2-droite");
    const V3 loin = g_pose[l->ent].p;
    g_pose[l->ent].p = v3(700, 60, 30), g_pose[l->ent].q = (Q4){0.38f * 0.25f, 0.2f, 0.95f, 0.1f}, passer(100, kTenu);
    peindre("casse-6-pres");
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
    peindre("casse-3-eclat");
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
}

// Réacteurs : plus de dégâts, mais jamais le dernier point
static void essai_reacteurs(void) {
    ciel();
    Loup *l = loup(v3(2500, 0, 0), 6);
    passer(300, kTenu);
    toucher(l, 1, 0, 10), etapes(1, kTenu);
    VOIR(vie(l) == 90, "sans marques : les dégâts du jeu (%d)", vie(l));
    ralentir();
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
    for (int casse = 0; casse < 2; casse++) {
        ciel();
        regler(R_CASSE, 2);
        Loup *l = loup(v3(2500, 0, 0), 4);
        passer(300, kTenu);
        if (casse) {
            Blesse b = blesse(l);
            b.cassees = 1, b.coups[0] = 3, b.vu = g_ns, b.vie = 100, b.quand[0] = g_ns;
            blesse_poser(&b);
        }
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
    VOIR(!blesse(l).cassees, "remis à neuf : ses ailes aussi");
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
    essai_reacteurs();
    essai_figures();
    essai_fumee();
    essai_neuf();
    essai_marques_boss();
    essai_bruit_casse();
    printf("casse : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
