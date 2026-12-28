// essai_vrille.c : les chasseurs touchés à l'aile, contre le faux jeu d'essai_jeu.c et de faux chasseurs des trois scripts : quel coup
// devient le dernier, de quel côté ils tombent, la règle du roulis apprise du jeu, la fumée tenue à l'aile, l'aile cachée.
// Les faux chasseurs suivent ce que l'on a lu des scripts (le coup noté par apply_projectile_damage, compté à l'étape suivante ; la
// chute) : ils ne prouvent pas que les vrais font de même.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_vrille essai_vrille.c -lm
//   ASAN_OPTIONS=detect_leaks=0 ./essai_vrille
#define main essai_jeu_main
#include "essai_jeu.c"
#undef main

enum { MODE = 0x3c, COUP = 0x60, DEGATS = 0x68, DE = 0x6c, TIR = 0x70, ROULIS = 0x90, TEMPS0 = 0x328, P_NO = 0x344, VIE = 0x348, CHUTE = 0x35c, GENRE = 0x364, CAMP = 0x368, SENS = 0x3a4 };
#define CH(h, k) EC((h)->o + (k), int32_t)
static const Q4 kMemeSens = {0, 0, 1, 0};   // il va dans le même sens que le joueur : sa droite est à droite (-y du monde)
static uint8_t *g_aide_o;                   // enemy_helper_singleton
typedef struct {
    uint8_t *o, *transf;
    int ent, classe;
    Q4 pose;             // sa rotation, avant qu'il ne roule
    float roulis;        // roll_ang, en degrés
    float tangage, lacet;   // quand il culbute
    int fige;            // son entité ne roule pas avec lui
    int eclate, chute;   // il a éclaté ; ses étapes de chute
} Chasseur;
static Chasseur g_chasseurs[40];
static int g_nchasseurs;
static struct { int chute, reste, sens; } g_sort;   // ce que le jeu tire au sort : wrk3, time0, fail_rotate_clockwise
static int g_convention = 1;                        // +1 : roll_ang qui monte fait descendre l'aile droite ; -1 : la gauche
static int g_roulis_en;                             // roll_ang est rangé : 0 en réel, 1 en entier, 2 ailleurs que là où on le lit
static int g_espace, g_protege;                     // un niveau dans l'espace ; la mission protège les ennemis
static int g_jeu_tire;                              // le jeu tire le sens du roulis à la mort, quoi qu'il y ait d'écrit
static int g_fumee_motif, g_retard_fumee;           // un chasseur sur rails fume aussi ; étapes avant qu'une requête ne voie une fumée
static uint8_t *g_trainees[64];                     // les fumées du jeu
static int g_ntrainees;

// Le journal du mod, gardé pour y compter des lignes
#define LIGNES 2048
static char g_journal[LIGNES][640];
static int g_njournal;
static void f_journal(const char *f, ...) {
    char *l = g_journal[g_njournal < LIGNES ? g_njournal++ : LIGNES - 1];
    va_list ap;
    va_start(ap, f);
    vsnprintf(l, sizeof *g_journal, f, ap);
    va_end(ap);
    if (getenv("ESSAI_JOURNAL")) puts(l);
}
static int dits(const char *quoi) {
    int n = 0;
    for (int i = 0; i < g_njournal; i++) n += strstr(g_journal[i], quoi) != NULL;
    return n;
}
static const char *g_ailes;   // RECOMP_EXTRAS_WINGS
static struct { int n; Valeur a[7]; } g_os;   // les appels à animation.set_bone_transform, et ce que le dernier a reçu
static const char *f_cfg_ailes(const char *n) { return !strcmp(n, "RECOMP_EXTRAS_WINGS") ? g_ailes : f_cfg(n); }

static void ciel(int carte) {   // un niveau neuf, sur cette carte
    remettre();
    VOIR(!atomic_load(&g_vrilles_n), "un autre niveau : il ne reste aucun chasseur d'avant (%d)", atomic_load(&g_vrilles_n));
    g_nchasseurs = g_ntrainees = g_njournal = 0;
    memset(&g_os, 0, sizeof g_os);
    g_sort.chute = 2, g_sort.reste = 300, g_sort.sens = 0;
    g_convention = 1, g_roulis_en = g_espace = g_protege = g_jeu_tire = g_fumee_motif = g_retard_fumee = 0;
    atomic_store(&g_autre_ms, 0), atomic_store(&g_vrille_inverse, 0), atomic_store(&g_vrille_verifiee, 0);
    g_vitesse = 0;
    g_aide_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(9, "enemy_helper_singleton", 0, NULL));
    EC(g_aide_o + 0x480, int32_t) = carte, g_aide_o[0x490] = 1;
}
static Chasseur *chasseur(int classe, V3 p, int genre, int p_no) {
    static const uint32_t base[] = {0x870ae048, 0x8ed78914, 0x8bea816f};
    Chasseur *h = &g_chasseurs[g_nchasseurs++];
    uint8_t *o = classe == CHASSEUR_MOTIF ? motif(p, genre, 1) : ennemi(classe == CHASSEUR_LOUP ? TYPE_LOUP : TYPE_KATINA, classe == CHASSEUR_LOUP ? "wolf.vscript" : "kt_enemy", p, 0);
    if (classe == CHASSEUR_LOUP) EC(o, uint64_t) = adr(type_de(TYPE_LOUP, "wolf.vscript", 3, base));
    *h = (Chasseur){.o = o, .classe = classe, .pose = kMemeSens};
    h->ent = entite_n(EC(fiche(o) + 8, uint64_t));
    h->transf = composant(h->ent, type_de(0x92f13f94, "transform", 0, NULL));
    refer(o + 0xf8, h->transf), refer(o + 0x128, g_etat_o), refer(o + 0x188, g_aide_o);
    g_pose[h->ent].q = h->pose;
    CH(h, GENRE) = genre, CH(h, P_NO) = p_no, CH(h, VIE) = 24, CH(h, SENS) = -1;
    return h;
}
static int modele(V3 p) {   // l'entité qui porte le modèle animé d'un vaisseau, à cet endroit
    const int e = nouvelle_entite(p);
    composant(e, type_de(TYPE_ANIMATION, "enemy_animation_controller.vscript", 0, NULL));
    return e;
}
static void poser(Chasseur *h) {   // son entité roule avec lui, autour de son avant (-x) ; ou culbute, en lacet et en tangage
    const float a = h->fige ? 0 : (float)g_convention * h->roulis / DEG / 2, t = h->tangage / DEG / 2, l = h->lacet / DEG / 2;
    g_pose[h->ent].q = q_fois(h->pose, q_fois((Q4){-sinf(a), 0, 0, cosf(a)}, q_fois((Q4){0, 0, sinf(l), cosf(l)}, (Q4){0, sinf(t), 0, cosf(t)})));
    if (g_roulis_en == 0) EC(h->o + ROULIS, float) = h->roulis;
    if (g_roulis_en == 1) EC(h->o + ROULIS, int32_t) = (int32_t)h->roulis;
}
// Son aile droite, plus bas (négatif) ou plus haut que son milieu ; et de quel côté il penche, comme kCote : 1 la droite descend
static float aile_droite(const Chasseur *h) { return q_tourner(g_pose[h->ent].q, v3(0, 1, 0)).z; }
static int penche(const Chasseur *h) { return aile_droite(h) < -0.1f ? 1 : aile_droite(h) > 0.1f ? 0 : -1; }
static Vrille *vrille_de(const Chasseur *h) {
    for (int i = 0; i < VRILLES; i++)
        if (g_vrilles[i].vu && g_vrilles[i].cle.rec == fiche(h->o)) return &g_vrilles[i];
    return NULL;
}
static int retenus(void) { return atomic_load(&g_vrilles_n); }

// Les fumées du jeu, comme dans essai_casse.c : elles suivent le milieu du vaisseau ; lâchées, elles s'éteignent après 1,4 s
static void fumee_du_jeu(const Chasseur *h) {
    const int e = nouvelle_entite(g_pose[h->ent].p);
    uint8_t *t = composant(e, type_de(TYPE_TRAINEE, "enemy_smoke_trail.vscript", 0, NULL)), *tr = composant(e, type_de(0x92f13f94, "transform", 0, NULL));
    refer(t + 0x40, h->transf), refer(t + 0x58, tr);
    if (g_retard_fumee) EC(fiche(t) + 0x44, int32_t) = 0, EC(t + 0x84, int32_t) = g_retard_fumee;   // pas encore visible d'une requête
    g_trainees[g_ntrainees++ & 63] = t;
}
static uint8_t *place_fumee(const uint8_t *t) { return (uint8_t *)(uintptr_t)EC(EC(t + 0x58, uint64_t), uint64_t); }
static V3 place_de(const uint8_t *t) { V3 p; memcpy(&p, place_fumee(t) + 0x200, 12); return p; }
static void etape_fumees(void) {
    for (int i = 0; i < g_ntrainees && i < 64; i++) {
        uint8_t *t = g_trainees[i];
        if (t[0x80]) continue;
        if (EC(t + 0x84, int32_t) > 0) { if (--EC(t + 0x84, int32_t) == 0) EC(fiche(t) + 0x44, int32_t) = -1; continue; }
        const uint64_t suit = EC(t + 0x40, uint64_t);
        if (suit && EC(suit + 0x44, int32_t) == -1) memcpy(place_fumee(t) + 0x200, &g_pose[entite_n(EC(suit + 8, uint64_t))].p, 12);
        else EC(t + 0x38, float) += 1 / 30.0f;
        if (EC(t + 0x38, float) > 1.4f) t[0x80] = 1, EC(fiche(t) + 0x44, int32_t) = 0;   // elle se détruit
    }
}

// Ce que le jeu fait d'un tir qui touche : il le note, sans rien vérifier
static Chasseur *g_ce_chasseur;
static struct { int de, tir, perte; V3 ou; } g_coup;
static void original_impact(SarCpu *c) {
    const Chasseur *h = g_ce_chasseur;
    VOIR(EC(g_vm + 0x18, uint64_t) == adr(h->o), "l'instance courante");
    CH(h, COUP) = 1, CH(h, 0x64) = 7, CH(h, DEGATS) = g_coup.perte, CH(h, DE) = g_coup.de, CH(h, TIR) = g_coup.tir;
    memcpy(h->o + 0x254, &g_coup.ou, 12);
    if (h->classe == CHASSEUR_MOTIF) CH(h, 0x334) = 2;
    for (int i = 0; i < 31; i++) c->x[i] = 0xbeef0000u + (uint64_t)i;   // ses registres à lui, que l'appelant peut lire
}
static void toucher_a(Chasseur *h, V3 ou, int de, int tir, int perte) {   // à cet endroit du monde ; par le mod, s'il s'y est mis
    SarCpu c;
    for (int i = 0; i < 31; i++) c.x[i] = 0xaaaa0000u + (uint64_t)i;
    c.x[0] = adr(&g_ctx), c.sp = 0, c.pc = fonction(h->classe == CHASSEUR_MOTIF ? F_IMPACT_MOTIF : F_IMPACT_BASE);
    EC(g_vm + 0x18, uint64_t) = adr(h->o);
    g_ce_chasseur = h, g_coup.de = de, g_coup.tir = tir, g_coup.perte = perte, g_coup.ou = ou, g_origine = original_impact, g_original_vu = 0;
    const SarCpu avant = c;
    const int vie = CH(h, VIE);
    int trouve = 0;
    for (int i = g_nrempl - 1; i >= 0 && !trouve; i--)
        if (g_rempl[i].adresse == c.pc) trouve = 1, g_rempl[i].fn(&c);
    if (!trouve) original_impact(&c);
    for (int k = 0; k < 31 && trouve; k++) VOIR(g_original_vu && g_avant_original.x[k] == avant.x[k], "x%d perdu avant l'original", k);
    for (int k = 0; k < 31; k++) VOIR(c.x[k] == 0xbeef0000u + (uint64_t)k, "x%d perdu après l'original", k);
    VOIR(CH(h, VIE) <= vie && CH(h, DEGATS) == perte && CH(h, COUP) == 1 && CH(h, DE) == de && CH(h, TIR) == tir, "ce que le jeu a noté du coup reste, et sa vie ne monte pas (%d -> %d)", vie, CH(h, VIE));
}
static void toucher(Chasseur *h, float ecart, int de, int tir, int perte) {   // à `ecart` de son milieu, vers sa droite, dans ses axes
    const Pose *e = &g_pose[h->ent];
    toucher_a(h, plus(e->p, q_tourner(e->q, v3(-5 * e->s.x, ecart * e->s.y, 3 * e->s.z))), de, tir, perte);
}

// Son étape, 30 fois par seconde : le coup noté lui est compté ; abattu, il tombe à partir de l'étape suivante, puis éclate
static void eclater(Chasseur *h) { h->eclate = 1, EC(fiche(h->o) + 0x44, int32_t) = 0, EC(fiche(h->transf) + 0x44, int32_t) = 0; }
static void original_etape(SarCpu *c) {
    Chasseur *h = g_ce_chasseur;
    (void)c;
    if (h->eclate) return;
    if (CH(h, MODE) == 2) {
        if (CH(h, COUP)) {
            if (!g_protege) CH(h, VIE) -= CH(h, DEGATS);
            if (CH(h, VIE) <= 0) {
                CH(h, MODE) = 3, EC(g_etat_o + 0x6c, int32_t)++;
                if (h->classe == CHASSEUR_MOTIF) {
                    CH(h, 0x334) = 10, CH(h, 0x32c) = 0;
                    CH(h, CHUTE) = g_espace ? 2 : g_sort.chute % 3, CH(h, TEMPS0) = g_espace ? 35 : 300;
                    if (g_fumee_motif) fumee_du_jeu(h);
                } else {
                    CH(h, CHUTE) = g_sort.chute & 1, CH(h, TEMPS0) = CH(h, DEGATS) >= 20 ? 0 : g_sort.reste;
                    fumee_du_jeu(h);
                }
                if (g_jeu_tire) CH(h, SENS) = g_sort.sens;
            }
        }
        CH(h, COUP) = 0;
    } else if (CH(h, MODE) == 3) {
        if (CH(h, TEMPS0) <= 0) { eclater(h); return; }
        CH(h, TEMPS0)--, h->chute++;
        if (CH(h, CHUTE) < 2) {
            if (CH(h, SENS) == -1) CH(h, SENS) = g_sort.sens;
            h->roulis += CH(h, SENS) == 0 ? 8 : -8;
        } else h->tangage += 11, h->lacet += 7;
        poser(h);
    }
}
static void etape_chasseur(Chasseur *h) {
    g_ce_chasseur = h;
    if (h->classe == CHASSEUR_LOUP) { appeler(F_LOUP, h->o, 0, original_etape); return; }   // par casse.h, qui ne doit rien y changer
    SarCpu c = {{0}};
    EC(g_vm + 0x18, uint64_t) = adr(h->o);
    original_etape(&c);
}
static void etapes(int n) {   // n étapes des ennemis ; le vaisseau du joueur en fait deux pendant ce temps
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < g_nchasseurs; j++) etape_chasseur(&g_chasseurs[j]);
        etape_fumees();
        passer(33, kRien);
    }
}

// animation.set_bone_transform : ce qu'on lui donne, vérifié à chaque appel. Et begin_smoke_trail, que casse.h demande pour Star Wolf.
static const char *os_dit(void) { return (const char *)(uintptr_t)EC(g_os.a[0].o, uint64_t); }
static int os_entite(void) { return entite_n(EC(g_os.a[1].o, uint64_t)); }
static int appel_vrille(SarCpu *c, uint64_t f) {
    if (f == kFonctions[F_FUMEE].adresse) { fumee_du_jeu(g_ce_chasseur); return 1; }
    if (f != kFonctions[F_OS].adresse) return 0;
    VOIR(c->x[0] == adr(g_vm) && c->x[8], "set_bone_transform : la machine, et où rendre");
    memcpy(g_os.a, (void *)(uintptr_t)c->x[1], sizeof g_os.a), g_os.n++;
    const uint64_t nom = EC(g_os.a[0].o, uint64_t), e = EC(g_os.a[1].o, uint64_t);
    const int dans = e >= adr(g_ents) && e < adr(g_ents) + 0xb8 * (uint64_t)g_nents && (e - adr(g_ents)) % 0xb8 == 0;
    Valeur veut[7] = {{{0}}};
    const float un = 1;
    const int32_t espace = 1, gen = dans ? EC(e + 0x50, int32_t) : 0;
    memcpy(veut[0].o, &nom, 8), veut[0].o[16] = 0xf;
    memcpy(veut[1].o, &e, 8), memcpy(veut[1].o + 8, &gen, 4), veut[1].o[16] = 0x13;
    memcpy(veut[2].o, &espace, 4), veut[2].o[16] = 1;
    veut[3].o[16] = 6, memcpy(veut[4].o + 12, &un, 4), veut[4].o[16] = 7, veut[5].o[16] = 6;
    veut[6].o[16] = 4, veut[6].o[17] = 1;
    for (int i = 0; i < 7; i++) VOIR(!memcmp(&g_os.a[i], &veut[i], sizeof(Valeur)), "set_bone_transform : sa valeur %d", i);
    VOIR(nom && (!strcmp(os_dit(), "wing_l_bind") || !strcmp(os_dit(), "wing_r_bind")), "set_bone_transform : le nom de l'os");
    int anime = 0;   // cette entité porte bien un modèle animé
    for (int j = 0; j < g_ncomps && dans; j++) {
        const uint64_t fi = adr(g_comps + 0x58 * j);
        anime |= EC(fi + 8, uint64_t) == e && EC(fi + 0x44, int32_t) == -1 && EC(EC(EC(fi, uint64_t), uint64_t) + 0x30, uint32_t) == TYPE_ANIMATION;
    }
    VOIR(anime, "set_bone_transform : sur une entité qui n'a pas de modèle animé");
    return 1;
}

// Sans les fonctions du jeu qu'il y faut : l'option allumée ne fait rien
static void essai_absente(void) {
    ciel(0);
    regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
    modele(v3(2500, 0, 0));
    toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "pas sûre : rien n'est écrit (vie %d)", CH(h, VIE));
    etapes(1), toucher(h, 40, 1, 0, 10), etapes(1), toucher(h, 40, 1, 0, 10), etapes(4);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 2 && CH(h, SENS) == -1 && !g_os.n && !retenus(), "le jeu l'abat à sa façon : wrk3 %d", CH(h, CHUTE));
}

// Éteinte : le chasseur est au jeu
static void essai_eteinte(void) {
    ciel(0);
    regler(R_VRILLE_OS, 1), regler(R_VRILLE_AILE, 90);   // sans l'option elle-même, ces deux-là ne font rien
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
    modele(v3(2500, 0, 0));
    toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "éteinte : rien n'est écrit (vie %d)", CH(h, VIE));
    etapes(1);
    VOIR(CH(h, VIE) == 14 && CH(h, MODE) == 2, "les dégâts du jeu : %d", CH(h, VIE));
    toucher(h, 40, 1, 0, 10), etapes(1), toucher(h, -40, 1, 0, 10), etapes(4);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 2 && CH(h, SENS) == -1 && h->tangage > 0, "abattu par le jeu, à sa façon : wrk3 %d", CH(h, CHUTE));
    VOIR(!g_os.n && !retenus() && !dits("fighter spin-outs"), "ni aile cachée, ni une ligne au journal");
}

// « Any wing hit » : un laser sur une aile l'abat de ce coup, et il roule de ce côté
static void essai_aile(void) {
    for (int cote = 0; cote < 2; cote++) {
        ciel(0);
        regler(R_VRILLE, 2);
        Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 300, 50), 1, 0), *voisin = chasseur(CHASSEUR_MOTIF, v3(2500, -400, 0), 1, 0);
        g_sort.chute = 2, g_sort.sens = cote;   // de lui-même, le jeu le ferait culbuter
        toucher(h, kCote[cote] * 10, 1, 0, 10);
        VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus() && dits("the body") == 1, "le milieu : rien n'est écrit (vie %d)", CH(h, VIE));
        etapes(1);
        VOIR(CH(h, VIE) == 14 && CH(h, MODE) == 2, "les dégâts du jeu : %d", CH(h, VIE));
        toucher(h, kCote[cote] * 160, 1, 0, 1);
        VOIR(CH(h, VIE) == 14 && !retenus() && dits("too far aside") == 1, "trop loin de lui : rien");
        etapes(1);
        g_dernier_son = 0;
        toucher(h, kCote[cote] * 40, 1, 0, 10);
        VOIR(CH(h, VIE) == 10 && CH(h, SENS) == (cote ? 0 : 1) && retenus() == 1, "l'aile : sa vie ramenée aux dégâts du coup (%d), sens %d", CH(h, VIE), CH(h, SENS));
        VOIR(!g_dernier_son && vrille_de(h) && vrille_de(h)->cote == cote, "retenu, sans bruit encore");
        etapes(1);
        VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && CH(h, TEMPS0) == 300, "abattu de ce coup, et il roulera : wrk3 %d, time0 %d", CH(h, CHUTE), CH(h, TEMPS0));
        VOIR(g_dernier_son == g_son_visee[SON_CASSE], "le bruit d'une aile qui cède");
        for (int i = 0; i < 9; i++) {
            etapes(1);
            VOIR(penche(h) == cote, "étape %d : il roule du côté touché (%f)", i, aile_droite(h));
        }
        VOIR(fabsf(fabsf(h->roulis) - 72) < 0.01f && EC(h->o + ROULIS, float) == h->roulis && h->tangage == 0, "de 8 degrés par étape, sans culbuter : %f", h->roulis);
        VOIR(CH(voisin, VIE) == 24 && CH(voisin, SENS) == -1 && CH(voisin, MODE) == 2, "son voisin n'a rien");
        VOIR(dits("fighter spin-outs: hit on") == 3 && dits("a wing: shot down") == 1 && dits("goes down") == 1, "une ligne par coup du joueur : %d", dits("fighter spin-outs: hit on"));
        etapes(300);
        VOIR(h->eclate && h->chute == 300 && !retenus(), "il éclate quand le jeu le veut, après %d étapes de chute, et il est oublié (%d)", h->chute, retenus());
    }
    // moins de vie que le coup n'en prend : elle n'est pas remontée ; dans l'espace, il roule aussi
    ciel(0);
    regler(R_VRILLE, 2);
    g_espace = 1;
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 10, 0);
    CH(h, VIE) = 5;
    toucher(h, -40, 105, 2, 10);
    VOIR(CH(h, VIE) == 5 && CH(h, SENS) == 1 && retenus() == 1, "moins de vie que de dégâts : pas remontée (%d)", CH(h, VIE));
    etapes(2);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && CH(h, TEMPS0) == 34 && penche(h) == 0, "dans l'espace : il roule, et sa chute dure ce que veut le jeu (%d)", CH(h, TEMPS0));
    // la droite d'un vaisseau qui va comme le joueur est à -y du monde ; et de face, à +y
    for (int face = 0; face < 2; face++)
        for (int cote = 0; cote < 2; cote++) {
            ciel(0);
            regler(R_VRILLE, 2);
            h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 4, 0);
            if (face) h->pose = g_pose[h->ent].q = (Q4){0, 0, 0, 1};
            toucher_a(h, v3(2500, (face ? 40 : -40) * kCote[cote], 0), 1, 0, 10);
            VOIR(vrille_de(h) && vrille_de(h)->cote == cote && CH(h, SENS) == (cote ? 0 : 1), "de %s, touché à %s", face ? "face" : "dos", cote ? "sa droite" : "sa gauche");
        }
}

// La taille des ailes : de là à 150 de son milieu, dans ses axes, quelle que soit son échelle
static void essai_taille(void) {
    static const struct { int taille; float ecart; int aile; } cas[] = {{50, 24, 0}, {50, 26, 1}, {20, 39, 0}, {20, 41, 1}, {90, 4, 0}, {90, 6, 1}, {90, 149, 1}, {90, 151, 0},
                                                                         {0, 39, 0}, {0, 41, 1}, {100, 4, 0}, {100, 6, 1}};   // le réglage est borné : 20 à 90
    for (size_t i = 0; i < sizeof cas / sizeof *cas; i++)
        for (int k = 0; k < 4; k++) {
            ciel(0);
            regler(R_VRILLE, 2), regler(R_VRILLE_AILE, cas[i].taille);
            Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 200, -100), 5, 0);
            if (k & 2) g_pose[h->ent].s = v3(2, 2, 2), h->pose = g_pose[h->ent].q = (Q4){0.5f, 0.5f, 0.5f, 0.5f};
            toucher(h, cas[i].ecart * kCote[k & 1], 1, 0, 10);
            VOIR((retenus() == 1) == cas[i].aile && CH(h, VIE) == (cas[i].aile ? 10 : 24), "taille %d, à %.0f : %d", cas[i].taille, cas[i].ecart * kCote[k & 1], retenus());
            VOIR(!cas[i].aile || vrille_de(h)->cote == (k & 1), "et du bon côté");
        }
}

// Ceux qui ne sont pas des chasseurs ordinaires, et les coups qui ne comptent pas : tout est laissé au jeu
typedef struct { int classe, genre, p_no, camp, carte; } Sorte;
static Chasseur *de_sorte(Sorte s) {
    ciel(s.carte);
    regler(R_VRILLE, 2);
    Chasseur *h = chasseur(s.classe, v3(2500, 0, 0), s.genre, s.p_no);
    CH(h, CAMP) = s.camp;
    return h;
}
static void intact(Chasseur *h, const char *quoi, int i) {
    VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "%s %d : rien n'est écrit (vie %d, sens %d)", quoi, i, CH(h, VIE), CH(h, SENS));
    etapes(1);
    VOIR(CH(h, VIE) == 24 - CH(h, DEGATS) || CH(h, MODE) != 2 || CH(h, DE) > 100, "%s %d : les dégâts du jeu (%d)", quoi, i, CH(h, VIE));
    VOIR(CH(h, MODE) != 3 && !retenus(), "%s %d : pas abattu", quoi, i);
}
static void essai_autres(void) {
    static const Sorte non[] = {
        {CHASSEUR_MOTIF, 2}, {CHASSEUR_MOTIF, 43}, {CHASSEUR_MOTIF, 3}, {CHASSEUR_MOTIF, 6}, {CHASSEUR_MOTIF, 12}, {CHASSEUR_MOTIF, 56}, {CHASSEUR_MOTIF, 77}, {CHASSEUR_MOTIF, -1},   // équipiers, nacelles, hors liste
        {CHASSEUR_MOTIF, 1, 4}, {CHASSEUR_MOTIF, 9, 7},                                                                         // un numéro de Star Wolf : jamais
        {CHASSEUR_LOUP, 0, 4, 0, 14}, {CHASSEUR_LOUP, 0, 5, 0, 17}, {CHASSEUR_LOUP, 0, 6, 0, 19}, {CHASSEUR_LOUP, 0, 7, 0, 18},   // Star Wolf
        {CHASSEUR_LOUP, 0, 0, 0, 14}, {CHASSEUR_LOUP, 0, 1, 0, 18}, {CHASSEUR_LOUP, 0, 9, 0, 17}, {CHASSEUR_LOUP, 0, 100, 0, 14},   // Bill, Katt, un missile...
        {CHASSEUR_LOUP, 0, 10, 0, 19}, {CHASSEUR_LOUP, 0, 20, 0, 16}, {CHASSEUR_LOUP, 0, 20, 0, 0}, {CHASSEUR_LOUP, 0, 99, 0, 2},   // pas sur une de ses cartes
        {CHASSEUR_KATINA, 0, 0, 1, 16}, {CHASSEUR_KATINA, 0, 0, 2, 16},                                                         // un ami
        {CHASSEUR_KATINA, 0, 0, 0, 14}, {CHASSEUR_KATINA, 0, 0, 0, 0}};                                                         // pas à Katina
    static const Sorte oui[] = {
        {CHASSEUR_MOTIF, 0}, {CHASSEUR_MOTIF, 1}, {CHASSEUR_MOTIF, 4}, {CHASSEUR_MOTIF, 5}, {CHASSEUR_MOTIF, 9}, {CHASSEUR_MOTIF, 10}, {CHASSEUR_MOTIF, 11}, {CHASSEUR_MOTIF, 15},
        {CHASSEUR_MOTIF, 54}, {CHASSEUR_MOTIF, 55}, {CHASSEUR_MOTIF, 1, 3, 1, 14}, {CHASSEUR_MOTIF, 1, 8, 0, 16},
        {CHASSEUR_LOUP, 0, 10, 0, 14}, {CHASSEUR_LOUP, 0, 99, 0, 17}, {CHASSEUR_LOUP, 0, 50, 0, 18}, {CHASSEUR_LOUP, 77, 11, 1, 18}, {CHASSEUR_KATINA, 0, 0, 0, 16}, {CHASSEUR_KATINA, 2, 4 + 96, 0, 16}};
    for (size_t i = 0; i < sizeof non / sizeof *non; i++) {
        Chasseur *h = de_sorte(non[i]);
        toucher(h, 40, 1, 0, 10);
        intact(h, "pas un chasseur", (int)i);
        VOIR(!dits("fighter spin-outs: hit on"), "ni compté parmi eux");
    }
    for (size_t i = 0; i < sizeof oui / sizeof *oui; i++) {
        Chasseur *h = de_sorte(oui[i]);
        toucher(h, 40, 1, 0, 10);
        VOIR(CH(h, VIE) == 10 && retenus() == 1 && dits("fighter spin-outs: hit on") == 1, "chasseur %d : son aile (vie %d)", (int)i, CH(h, VIE));
        etapes(1);
        VOIR(CH(h, MODE) == 3, "chasseur %d : abattu", (int)i);
    }
    const Sorte motif_ = {CHASSEUR_MOTIF, 1}, loup_ = {CHASSEUR_LOUP, 0, 30, 0, 14};
    // pas un tir du joueur
    static const int de[] = {0, 2, 3, 100, 102, 104, 106, 110, 112, -1}, du_joueur[] = {1, 105, 111};
    for (size_t i = 0; i < sizeof de / sizeof *de; i++) {
        Chasseur *h = de_sorte(motif_);
        toucher(h, 40, de[i], 0, 10);
        VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "un tir de %d : rien n'est écrit", de[i]);
    }
    for (size_t i = 0; i < sizeof du_joueur / sizeof *du_joueur; i++) {
        Chasseur *h = de_sorte(motif_);
        toucher(h, 40, du_joueur[i], 0, 10);
        VOIR(CH(h, VIE) == 10 && retenus() == 1, "un tir de %d : c'est le joueur", du_joueur[i]);
    }
    // un tir chargé, une bombe : ils touchent tout autour, pas une aile
    for (int tir = 0; tir < 11; tir++) {
        Chasseur *h = de_sorte(motif_);
        toucher(h, -40, 1, tir, 10);
        VOIR((retenus() == 1) == (tir < 3) && CH(h, VIE) == (tir < 3 ? 10 : 24), "tir %d : %d", tir, retenus());
        VOIR(tir < 3 || dits("a wing, but not a laser") == 1, "dit au journal");
    }
    // un coup sans dégâts ; il dort ; il tombe déjà ; un autre coup attend déjà son étape
    Chasseur *h = de_sorte(motif_);
    toucher(h, 40, 1, 0, 0), intact(h, "sans dégâts", 0);
    toucher(h, 40, 1, 0, -5);
    VOIR(CH(h, VIE) == 24 && !retenus(), "des dégâts négatifs : rien");
    for (int mode = 0; mode < 6; mode++) {
        if (mode == 2) continue;
        h = de_sorte(motif_);
        CH(h, MODE) = mode, toucher(h, 40, 1, 0, 10);
        VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "mode %d : rien n'est écrit", mode);
    }
    h = de_sorte(motif_);
    toucher(h, 0, 102, 0, 3), toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "un coup attendait déjà : rien n'est écrit");
    // à plusieurs
    h = de_sorte(motif_);
    atomic_store(&g_autre_ms, g_ns / 1000000u);
    toucher(h, 40, 1, 0, 10), intact(h, "à plusieurs", 0);
    atomic_store(&g_autre_ms, 0);
    // un ami sur rails, d'un genre de la liste
    h = de_sorte(motif_), h->o[0x496] = 1;
    toucher(h, 40, 1, 0, 10), intact(h, "un ami sur rails", 0);
    // la carte ne se lit pas : un chasseur du script « wolf » n'est pas reconnu ; un chasseur sur rails, si
    h = de_sorte(loup_), g_aide_o[0x490] = 4;
    toucher(h, 40, 1, 0, 10), intact(h, "carte illisible", 0);
    h = de_sorte(loup_), h->o[0x198] = 0;
    toucher(h, 40, 1, 0, 10), intact(h, "sans enemy_helper_singleton", 0);
    h = de_sorte(motif_), h->o[0x198] = 0;
    toucher(h, 40, 1, 0, 10);
    VOIR(retenus() == 1, "sur rails : la carte ne compte pas");
    // sa place ne se lit pas
    h = de_sorte(motif_), g_pose[h->ent].p.y = NAN;
    toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 24 && !retenus() && dits("its place is unknown") == 1, "sa place est inconnue : rien");
    // un ennemi d'un autre script, par le même gestionnaire (enemy_base)
    h = de_sorte(loup_), EC(h->o, uint64_t) = adr(type_de(0x1c91c4bb, "boss_x", 1, kBase));
    toucher(h, 40, 1, 0, 10), intact(h, "un autre script", 0);
    VOIR(!dits("fighter spin-outs"), "sans une ligne");
    // ceux que le joueur touche sans qu'ils soient dans la liste : une ligne par genre, une seule fois
    ciel(0);
    regler(R_VRILLE, 2);
    Chasseur *a = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 91, 0), *b = chasseur(CHASSEUR_MOTIF, v3(2500, 500, 0), 92, 0);
    toucher(a, 40, 1, 0, 1), etapes(1), toucher(a, 0, 1, 0, 1), etapes(1), toucher(b, 0, 1, 0, 1), etapes(1), toucher(a, 0, 102, 0, 1), etapes(1);
    VOIR(dits("not listed: patterned chno 91") == 1 && dits("not listed: patterned chno 92") == 1 && dits("not listed") == 2, "hors liste : dits une fois chacun (%d)", dits("not listed"));
}

// Les chasseurs des scripts « wolf » et « kt_enemy » : time0 à 0 les ferait éclater sans tomber
static void essai_as(void) {
    static const struct { int classe, carte, reste, perte, chute; } cas[] = {
        {CHASSEUR_LOUP, 14, 0, 10, 0},   {CHASSEUR_LOUP, 17, 0, 10, 1},    {CHASSEUR_LOUP, 18, 200, 10, 0}, {CHASSEUR_LOUP, 14, 300, 25, 1}, {CHASSEUR_LOUP, 18, 50, 10, 1},
        {CHASSEUR_KATINA, 16, 0, 10, 0}, {CHASSEUR_KATINA, 16, 300, 30, 1}, {CHASSEUR_KATINA, 16, 200, 19, 0}};
    for (size_t i = 0; i < sizeof cas / sizeof *cas; i++)
        for (int cote = 0; cote < 2; cote++) {
            ciel(cas[i].carte);
            regler(R_VRILLE, 2), regler(R_CASSE, 2);   // les parties de Star Wolf allumées aussi : rien n'y change
            Chasseur *h = chasseur(cas[i].classe, v3(2500, 0, 0), 0, 30);
            CH(h, VIE) = 60;
            g_sort.chute = cas[i].chute, g_sort.reste = cas[i].reste, g_sort.sens = cote;
            toucher(h, kCote[cote] * 40, 1, 0, cas[i].perte);
            VOIR(CH(h, VIE) == cas[i].perte && retenus() == 1, "cas %d : sa vie ramenée aux dégâts (%d)", (int)i, CH(h, VIE));
            etapes(1);
            const int veut = cas[i].reste == 0 || cas[i].perte >= 20 ? 50 : cas[i].reste;
            VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == cas[i].chute && CH(h, TEMPS0) == veut, "cas %d : abattu ; time0 %d, attendu %d ; wrk3 %d", (int)i, CH(h, TEMPS0), veut, CH(h, CHUTE));
            etapes(1);
            VOIR(!h->eclate && CH(h, TEMPS0) == veut - 1 && penche(h) == cote, "cas %d : il tombe au lieu d'éclater, du bon côté (%f)", (int)i, aile_droite(h));
            etapes(veut - 2);
            VOIR(!h->eclate && CH(h, TEMPS0) == 1, "cas %d : time0 n'est remonté qu'une fois (%d)", (int)i, CH(h, TEMPS0));
            etapes(2);
            VOIR(h->eclate && !retenus(), "cas %d : puis il éclate", (int)i);
        }
}

// « Picked wing » : l'aile choisie par le joueur, verrou tenu, quel que soit le tir et où qu'il touche. Le verrou est publié ici à
// la main, comme le fait le réticule.
static void choisir(const Chasseur *h, int partie, int seul, uint64_t ns) {
    Vise s;
    LIRE(s, g_vise);
    s.ns = ns, s.seul = seul, s.v.actif = 1, s.v.cle = (Cle){fiche(h->o), EC(fiche(h->o) + 0x40, int32_t), partie};
    PUBLIER(g_vise, s);
}
static void essai_choisie(void) {
    static const struct { int mode, partie, seul, vieux, autre; float ecart; int tir, veut; } cas[] = {   // veut : -1 rien, 0 la gauche, 1 la droite
        {1, -2, 0, 0, 0, 40, 0, -1},         // aucun verrou
        {1, -1, 0, 0, 0, 40, 0, -1},         // le vaisseau entier
        {1, ZONE + 1, 0, 0, 0, 0, 0, 1},     // l'aile droite choisie, touché au milieu
        {1, ZONE, 0, 0, 0, 40, 0, 0},        // la gauche choisie, touché à droite
        {1, ZONE + 1, 0, 0, 0, -40, 4, 1},   // d'un tir chargé, de l'autre côté
        {1, ZONE, 0, 0, 0, 500, 7, 0},       // d'une bombe, qui éclate loin de lui
        {1, ZONE + 1, 1, 0, 0, 40, 0, -1},   // pris par le mod de lui-même
        {1, ZONE + 1, 0, 1, 0, 40, 0, -1},   // un verrou qui date
        {1, ZONE + 1, 0, 0, 1, 40, 0, -1},   // sur un autre
        {1, ZONE + 2, 0, 0, 0, 40, 0, -1},   // une zone qui n'est pas une aile
        {1, 3, 0, 0, 0, 40, 0, -1},          // une boîte du jeu
        {2, ZONE, 0, 0, 0, 40, 0, 0},        // « Any wing hit » : l'aile choisie d'abord
        {2, ZONE + 1, 0, 0, 0, 0, 5, 1},
        {2, -1, 0, 0, 0, 40, 0, 1},          // sinon, là où le tir touche
        {2, ZONE, 0, 0, 1, -40, 0, 0},
        {2, ZONE, 0, 1, 0, 40, 0, 1},
        {2, ZONE, 1, 0, 0, 40, 0, 1},
        {2, ZONE + 1, 0, 0, 1, 40, 4, -1}};   // et là, un tir chargé ne compte pas
    for (size_t i = 0; i < sizeof cas / sizeof *cas; i++) {
        ciel(0);
        regler(R_VRILLE, cas[i].mode);
        Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 9, 0), *k = chasseur(CHASSEUR_MOTIF, v3(2500, 600, 0), 9, 0);
        g_sort.chute = 1, g_sort.sens = cas[i].veut == 1;
        if (cas[i].partie > -2) choisir(cas[i].autre ? k : h, cas[i].partie, cas[i].seul, cas[i].vieux ? g_ns - 400000000u : g_ns);
        toucher(h, cas[i].ecart, 1, cas[i].tir, 10);
        if (cas[i].veut < 0) {
            VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "cas %d : rien n'est écrit (vie %d)", (int)i, CH(h, VIE));
            VOIR(cas[i].mode != 1 || dits("no wing picked") == 1, "cas %d : dit au journal", (int)i);
            continue;
        }
        VOIR(CH(h, VIE) == 10 && CH(h, SENS) == (cas[i].veut ? 0 : 1) && vrille_de(h) && vrille_de(h)->cote == cas[i].veut, "cas %d : l'aile %d (vie %d, sens %d)", (int)i, cas[i].veut, CH(h, VIE), CH(h, SENS));
        VOIR(dits("the wing picked: shot down") == (zone((Cle){0, 0, cas[i].partie}) && !cas[i].autre && !cas[i].vieux && !cas[i].seul), "cas %d : choisie ou non, dit au journal", (int)i);
        etapes(5);
        VOIR(CH(h, MODE) == 3 && penche(h) == cas[i].veut && CH(k, VIE) == 24 && CH(k, SENS) == -1, "cas %d : il tombe de ce côté, l'autre n'a rien", (int)i);
    }
}
// À FAIRE avec le point 6 du brief (les zones d'aile des chasseurs dans recenser(), cibles.h) : ci-dessus le verrou est publié à la
// main, parce que sans ces zones casse_verrou() rend au vaisseau entier tout verrou tenu sur l'aile d'un chasseur. Quand elles y
// seront, ajouter ici l'essai qui les choisit pour de bon, comme essai_ailes() dans essai_casse.c : le ralenti, un coup de stick à
// droite, verrou().cle.partie == ZONE + 1 sur un chasseur de la liste (et pas sur un autre, ni l'option éteinte), le tir, la chute de
// ce côté ; puis leurs marques.
static void essai_zones_a_faire(void) {}

// La règle du roulis : apprise du premier qui tombe quand le jeu tourne dans l'autre sens, et gardée pour les suivants
static void essai_regle(void) {
    for (int cas = 0; cas < 12; cas++) {   // roll_ang en réel, en entier, ou illisible : l'entité qui tourne suffit
        const int conv = cas & 1 ? -1 : 1, premier = cas >> 1 & 1;
        ciel(0);
        g_convention = conv, g_roulis_en = cas >> 2;
        regler(R_VRILLE, 2);
        Chasseur *a = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0), *b = chasseur(CHASSEUR_MOTIF, v3(2500, 600, 0), 4, 0), *d = chasseur(CHASSEUR_MOTIF, v3(2500, -600, 0), 5, 0);
        g_sort.chute = 0;
        toucher(a, kCote[premier] * 40, 1, 0, 10), etapes(1);
        VOIR(CH(a, MODE) == 3 && CH(a, SENS) == (premier ? 0 : 1), "au départ : la droite veut 0, la gauche 1 (%d)", CH(a, SENS));
        etapes(2);
        if (conv > 0) {
            VOIR(penche(a) == premier && !atomic_load(&g_vrille_inverse) && dits("roll rule confirmed") == 1 && !dits("roll rule learned"), "la supposition était la bonne : confirmée (%d)", dits("roll rule confirmed"));
        } else {
            VOIR(atomic_load(&g_vrille_inverse) == 1 && dits("roll rule learned") == 1 && CH(a, SENS) == (premier ? 1 : 0), "le jeu tourne dans l'autre sens : appris en deux étapes (%d)", dits("roll rule learned"));
            VOIR(penche(a) == !premier, "il était parti du mauvais côté");
            etapes(6);
            VOIR(penche(a) == premier, "et revient du bon : %f", aile_droite(a));
            VOIR(dits("roll rule confirmed") == 1 && dits("roll rule learned") == 1, "puis confirmée, une fois");
        }
        for (int k = 0; k < 2; k++) {   // les suivants, des deux côtés : du bon dès leur première étape
            Chasseur *s = k ? d : b;
            const int cote = k ? premier : !premier;
            toucher(s, kCote[cote] * 40, 1, 0, 10), etapes(1);
            for (int i = 0; i < 8; i++) {
                etapes(1);
                VOIR(penche(s) == cote, "le suivant %d, étape %d : du bon côté (%f)", k, i, aile_droite(s));
            }
        }
        VOIR(dits("roll rule confirmed") == 1 && dits("roll rule learned") == (conv < 0) && atomic_load(&g_vrille_inverse) == (conv < 0), "dit une fois par session");
    }
    for (int cas = 0; cas < 6; cas++) {
        const int conv = cas & 1 ? -1 : 1;
        // son entité ne roule pas avec lui : rien à en apprendre
        ciel(0);
        g_convention = conv, g_roulis_en = cas >> 1;
        regler(R_VRILLE, 2);
        g_sort.chute = 0;
        Chasseur *a = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
        a->fige = 1;
        toucher(a, 40, 1, 0, 10), etapes(14);
        VOIR(!atomic_load(&g_vrille_inverse) && dits("can't tell") == (g_roulis_en < 2 ? 2 : 0) && !dits("roll rule learned") && !dits("roll rule confirmed"), "une entité qui ne roule pas : la règle reste (%d)", dits("can't tell"));
        // il culbute malgré tout (un autre script le lui redit) : son entité tourne autrement, rien à en apprendre non plus
        Chasseur *b = chasseur(CHASSEUR_MOTIF, v3(2500, 600, 0), 1, 0);
        toucher(b, -40, 1, 0, 10), etapes(1);
        for (int i = 0; i < 10; i++) CH(b, CHUTE) = 3, etapes(1);
        VOIR(!atomic_load(&g_vrille_inverse) && !dits("roll rule learned") && !dits("roll rule confirmed") && b->tangage > 100, "il culbute : la règle reste");
        // le jeu tire le sens au sort en l'abattant : redit avant sa première étape de chute, sans rien en conclure de faux
        for (int cote = 0; cote < 2; cote++) {
            ciel(0);
            g_convention = conv, g_roulis_en = cas >> 1, g_jeu_tire = 1;
            atomic_store(&g_vrille_inverse, conv < 0);
            regler(R_VRILLE, 2);
            g_sort.chute = 1, g_sort.sens = (cote == 1) != (conv < 0);   // l'autre valeur
            a = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
            toucher(a, kCote[cote] * 40, 1, 0, 10), etapes(1);
            VOIR(CH(a, SENS) == !g_sort.sens, "le sens tiré par le jeu est récrit : %d", CH(a, SENS));
            for (int i = 0; i < 8; i++) {
                etapes(1);
                VOIR(penche(a) == cote, "étape %d : du bon côté (%f)", i, aile_droite(a));
            }
            VOIR(atomic_load(&g_vrille_inverse) == (conv < 0) && !dits("roll rule learned") && dits("roll rule confirmed") == 1, "et la règle reste : %d", atomic_load(&g_vrille_inverse));
        }
    }
}

// La fumée du jeu, reprise et tenue à l'aile touchée ; lâchée quand il n'est plus là
static V3 a_l_aile(const Chasseur *h, int cote) {
    const Pose *e = &g_pose[h->ent];
    return plus(e->p, q_tourner(e->q, v3(0, kCote[cote] * 30 * e->s.y, 0)));
}
static void essai_fumee(void) {
    for (int cas = 0; cas < 4; cas++)   // vue tout de suite ; plus tard ; un vaisseau deux fois plus grand ; la fumée n'est pas sûre
        for (int cote = 0; cote < 2; cote++) {
            ciel(14);
            regler(R_VRILLE, 2);
            g_retard_fumee = cas == 1 ? 5 : 0, g_vrille_fumee = cas != 3;
            g_sort.chute = 0, g_sort.reste = 200;
            Chasseur *h = chasseur(CHASSEUR_LOUP, v3(2500, 0, 0), 0, 20), *k = chasseur(CHASSEUR_LOUP, v3(2500, 900, 0), 0, 21);
            if (cas == 2) g_pose[h->ent].s = v3(2, 2, 2);
            CH(k, VIE) = 5, toucher(k, 0, 1, 0, 10), etapes(1);   // un autre, que le jeu abat tout seul : sa fumée n'est pas à nous
            VOIR(CH(k, MODE) == 3 && g_ntrainees == 1 && !retenus(), "abattu au milieu : la fumée du jeu");
            toucher(h, kCote[cote] * 40, 1, 0, 10), etapes(9);
            uint8_t *t = g_trainees[1];
            VOIR(g_ntrainees == 2 && EC(g_trainees[0] + 0x40, uint64_t) == fiche(k->transf), "celle de l'autre lui reste");
            if (cas == 3) {
                VOIR(EC(t + 0x40, uint64_t) == fiche(h->transf) && penche(h) == cote, "pas sûre : la fumée est laissée au jeu, et il tombe quand même");
                g_vrille_fumee = 1;
                continue;
            }
            VOIR(!EC(t + 0x40, uint64_t) && t[0x50] == 0x12 && vrille_de(h)->fumee.etat == FUMEE_TENUE, "reprise au jeu");
            for (int i = 0; i < 90; i++) {   // trois secondes : elle ne s'éteint pas, et reste à l'aile, qui tourne avec lui
                g_pose[h->ent].p = plus(g_pose[h->ent].p, v3(3, -4, 1));
                etapes(1);
                VOIR(norme(moins(place_de(t), a_l_aile(h, cote))) < 0.1f, "à son aile : à %f", norme(moins(place_de(t), a_l_aile(h, cote))));
            }
            VOIR(norme(moins(place_de(t), g_pose[h->ent].p)) > (cas == 2 ? 59 : 29), "pas à son milieu");
            VOIR(!t[0x80] && EC(t + 0x38, float) < 0.1f, "elle ne s'éteint pas");
            etapes(120);
            VOIR(h->eclate && !retenus(), "il éclate");
            etapes(50);
            VOIR(t[0x80], "lâchée, elle s'éteint d'elle-même");
        }
    // un chasseur sur rails : avec sa fumée s'il en a une ; sinon, sans insister
    for (int fume = 0; fume < 2; fume++) {
        ciel(0);
        regler(R_VRILLE, 2);
        g_sort.chute = 0, g_fumee_motif = fume;
        Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
        const int recherches = g_recherches;
        toucher(h, -40, 1, 0, 10), etapes(25);
        if (fume) VOIR(g_ntrainees == 1 && vrille_de(h)->fumee.etat == FUMEE_TENUE && norme(moins(place_de(g_trainees[0]), a_l_aile(h, 0))) < 0.1f, "sur rails : sa fumée à l'aile gauche");
        else VOIR(!g_ntrainees && vrille_de(h)->fumee.etat == FUMEE_PERDUE && g_recherches - recherches == 31, "pas de fumée : il n'insiste pas (%d recherches)", g_recherches - recherches);
    }
}

// L'aile perdue ne se voit plus : sur le tripode, par l'entité de son modèle animé
static void essai_os(void) {
    for (int cote = 0; cote < 2; cote++) {
        ciel(0);
        regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
        g_sort.chute = 0;
        Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
        modele(v3(2500, 100, 0)), modele(v3(2540, 0, 0));
        const int pres = modele(v3(2500, 0, 20));
        modele(v3(2500, -30, 30)), modele(v3(900, 0, 0));
        toucher(h, kCote[cote] * 40, 1, 0, 10);
        VOIR(!g_os.n, "pas avant qu'il ne tombe");
        etapes(1);
        VOIR(g_os.n >= 1 && os_entite() == pres && !strcmp(os_dit(), cote ? "wing_r_bind" : "wing_l_bind"), "l'os de l'aile touchée, sur le modèle le plus proche : %d appels, %s", g_os.n, g_os.n ? os_dit() : "");
        const int n = g_os.n;
        etapes(5);
        VOIR(g_os.n >= n + 5 && os_entite() == pres, "redit à chaque passe tant qu'il tombe : %d", g_os.n - n);
        // son modèle disparaît : plus jamais
        EC(g_ents + 0xb8 * pres + 0x50, int32_t) += 1000;
        const int m = g_os.n;
        etapes(5);
        VOIR(g_os.n == m, "son modèle n'est plus là : plus d'appel (%d)", g_os.n - m);
    }
    for (int cas = 0; cas < 6; cas++) {   // un autre genre ; pas de modèle à moins de 60 ; l'option éteinte ; la fonction n'est pas sûre ; ôtée en route ; tous les genres
        static const Sorte sortes[] = {{CHASSEUR_MOTIF, 1}, {CHASSEUR_MOTIF, 9}, {CHASSEUR_LOUP, 0, 30, 0, 14}, {CHASSEUR_KATINA, 0, 0, 0, 16}};
        for (int s = 0; s < 4; s++) {
            if (cas == 0 ? s == 1 : cas < 5 && s != 1) continue;   // d'abord les autres que le tripode ; puis lui seul ; enfin tous
            Chasseur *h = de_sorte(sortes[s]);
            g_sort.chute = 0, g_sort.reste = 100;
            regler(R_VRILLE_OS, cas != 2), g_vrille_os_sure = cas != 3, g_vrille_toutes = cas == 5;
            const int sien = modele(v3(2500, cas == 1 ? 61 : 10, 0));
            toucher(h, 40, 1, 0, 10), etapes(4);
            if (cas == 4) {
                VOIR(g_os.n > 0, "son aile est ôtée");
                regler(R_VRILLE_OS, 0);
                const int n = g_os.n;
                etapes(4);
                VOIR(g_os.n == n && penche(h) == 1, "l'option ôtée en route : plus d'appel, et il tombe toujours");
            } else if (cas == 5) VOIR(g_os.n > 0 && os_entite() == sien && !strcmp(os_dit(), "wing_r_bind"), "RECOMP_EXTRAS_WINGS=all : essayé sur %s", kChasseurs[sortes[s].classe]);
            else VOIR(!g_os.n && CH(h, MODE) == 3, "cas %d, sorte %d : aucun appel (%d)", cas, s, g_os.n);
            if (cas == 1) {   // sa fumée non plus n'y est pas : après une demi-seconde, il ne cherche plus rien
                etapes(16);
                const int recherches = g_recherches;
                etapes(10);
                VOIR(dits("none near this one") == 1 && g_recherches == recherches && !g_os.n, "aucun modèle près de lui : dit une fois, et il ne cherche plus (%d)", g_recherches - recherches);
            }
            g_vrille_os_sure = 1, g_vrille_toutes = 0;
        }
    }
    // RECOMP_EXTRAS_WINGS=all, sans modèle animé près de lui : jamais sans entité
    ciel(0);
    regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
    g_vrille_toutes = 1, g_sort.chute = 0;
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 4, 0);
    toucher(h, 40, 1, 0, 10), etapes(8);
    VOIR(!g_os.n && CH(h, MODE) == 3, "aucun modèle animé dans le jeu : aucun appel");
    g_vrille_toutes = 0;
}

// La table : plus de chasseurs que de places ; une fiche qui resert ; ceux qui survivent ; l'option ôtée pendant une chute
static void essai_places(void) {
    ciel(0);
    regler(R_VRILLE, 2);
    for (int i = 0; i < VRILLES + 3; i++) chasseur(CHASSEUR_MOTIF, v3(2500 + 150 * (float)(i % 3), 300 * (float)(i - 7), 0), 1, 0);
    for (int i = 0; i < VRILLES + 3; i++) g_ns += 1000000, toucher(&g_chasseurs[i], 40, 1, 0, 10);
    int gardes = 0, morts = 0, roulent = 0;
    for (int i = 0; i < VRILLES + 3; i++) gardes += (vrille_de(&g_chasseurs[i]) != NULL) == (i >= 3);
    VOIR(retenus() == VRILLES && gardes == VRILLES + 3, "%d places : les plus vieux laissent la leur (%d retenus)", VRILLES, retenus());
    etapes(1);
    for (int i = 0; i < VRILLES + 3; i++) morts += CH(&g_chasseurs[i], MODE) == 3, roulent += CH(&g_chasseurs[i], CHUTE) == 0;
    VOIR(morts == VRILLES + 3 && roulent == VRILLES, "tous abattus ; %d roulent, les autres tombent comme le jeu veut", roulent);
    etapes(310);
    for (int i = 0; i < VRILLES + 3; i++) morts -= g_chasseurs[i].eclate;
    VOIR(!morts && !retenus(), "tous éclatent, la table est vide (%d)", retenus());
    // le même, touché deux fois avant de tomber : une seule place
    ciel(0);
    regler(R_VRILLE, 2);
    g_protege = 1;
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
    toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 10 && retenus() == 1, "son aile");
    // la mission le protège : il survit, sa vie n'est pas remontée, et il est oublié
    etapes(1);
    VOIR(CH(h, MODE) == 2 && CH(h, VIE) == 10 && !retenus() && dits("survived") == 1, "protégé : il survit (vie %d), oublié (%d)", CH(h, VIE), retenus());
    toucher(h, -40, 1, 0, 10);
    VOIR(retenus() == 1 && vrille_de(h)->cote == 0 && CH(h, SENS) == 1, "touché de nouveau, de l'autre côté : une place, la sienne");
    g_protege = 0, g_sort.chute = 2;
    etapes(4);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && penche(h) == 0, "plus protégé : abattu, de ce côté");
    // un autre coup prend la place du nôtre avant son étape
    ciel(0);
    regler(R_VRILLE, 2);
    h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
    toucher(h, 40, 1, 0, 10), toucher(h, 0, 102, 0, 1), etapes(1);
    VOIR(CH(h, MODE) == 2 && CH(h, VIE) == 9 && !retenus() && dits("survived") == 1, "un autre coup à la place du nôtre : il survit (vie %d)", CH(h, VIE));
    for (int i = 0; i < 3; i++) toucher(h, 0, 1, 0, 3), etapes(1);
    etapes(3);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 2 && h->tangage > 0, "abattu plus tard au milieu : il tombe comme le jeu veut");
    // sa fiche resert à un autre, tout neuf : il n'hérite de rien
    ciel(0);
    regler(R_VRILLE, 2);
    g_sort.chute = 0;
    h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
    toucher(h, 40, 1, 0, 10), etapes(3);
    VOIR(CH(h, MODE) == 3 && retenus() == 1, "il tombe");
    EC(fiche(h->o) + 0x40, int32_t) += 7;
    CH(h, MODE) = 2, CH(h, VIE) = 24, CH(h, SENS) = -1, CH(h, CHUTE) = 2, CH(h, COUP) = 0, h->roulis = 0, h->chute = 0, poser(h);
    etapes(3);
    VOIR(!retenus() && CH(h, SENS) == -1 && CH(h, CHUTE) == 2 && CH(h, VIE) == 24 && dits("is gone") == 1, "une fiche resservie n'hérite de rien (sens %d, wrk3 %d)", CH(h, SENS), CH(h, CHUTE));
    toucher(h, -40, 1, 0, 10), etapes(3);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && penche(h) == 0, "et lui-même se touche à l'aile comme un autre");
    // l'option ôtée pendant qu'il tombe, ou un deuxième joueur qui arrive : rendu au jeu, plus rien n'est écrit
    for (int cas = 0; cas < 2; cas++) {
        ciel(0);
        regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
        g_sort.chute = 0;
        h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
        modele(v3(2500, 0, 0));
        toucher(h, 40, 1, 0, 10), etapes(3);
        VOIR(g_os.n > 0 && retenus() == 1, "il tombe, son aile ôtée");
        if (cas) atomic_store(&g_autre_ms, g_ns / 1000000u);
        else regler(R_VRILLE, 0);
        passer(40, kRien);
        const int n = g_os.n;
        CH(h, SENS) = 7;
        etapes(3);
        VOIR(!retenus() && CH(h, SENS) == 7 && g_os.n == n, "%s : rendu au jeu", cas ? "à plusieurs" : "l'option ôtée");
    }
}

// Le film voit toujours mourir celui qui est abattu à l'aile : par le joueur, à l'étape où le jeu l'abat
static void essai_film_voit(void) {
    ciel(0);
    regler(R_VRILLE, 2);
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
    SarCpu c = {{0}};
    Proie mort = {.vaut = 0};
    const Lieu l = {.etat = adr(g_etat_o), .p = g_pose[g_ent_vaisseau].p, .oeil_q = q_vers(v3(1, 0, 0))};
    film_oublier();
    EC(g_vm + 0x18, uint64_t) = adr(g_vaisseau_o);
    VOIR(!film_guetter(&c, adr(g_vm), &l, &mort) && g_guet.n == 1, "le film le guette (%d)", g_guet.n);
    toucher(h, 40, 1, 0, 10), etape_chasseur(h);
    appeler(g_genre, g_vaisseau_o, 0, original_vol);   // l'étape du vaisseau du joueur : notre passe
    VOIR(CH(h, MODE) == 3 && vrille_de(h) && vrille_de(h)->tombe == 1, "abattu, et vu par la passe");
    EC(g_vm + 0x18, uint64_t) = adr(g_vaisseau_o);
    VOIR(film_guetter(&c, adr(g_vm), &l, &mort) && mort.cle.rec == fiche(h->o) && mort.vaut, "le film le voit mourir, par le joueur");
    film_oublier();
}

// N'importe quoi dans la mémoire des chasseurs, des coups et des réglages au hasard : ni plantage, ni vie qui monte, ni rien d'écrit
// chez ceux qui ne sont pas des chasseurs ordinaires
static int ordinaire(const Chasseur *h) {
    static const int genres[] = {0, 1, 4, 5, 9, 10, 11, 15, 54, 55};
    const int p_no = CH(h, P_NO), carte = h->o[0x198] == 0x12 && g_aide_o[0x490] == 1 ? EC(g_aide_o + 0x480, int32_t) : -1;
    if (p_no >= 4 && p_no <= 7) return 0;
    if (h->classe == CHASSEUR_LOUP) return p_no >= 10 && p_no <= 99 && (carte == 14 || carte == 17 || carte == 18);
    if (h->classe == CHASSEUR_KATINA) return CH(h, CAMP) == 0 && carte == 16;
    if (h->o[0x496] & 1) return 0;
    for (size_t i = 0; i < sizeof genres / sizeof *genres; i++)
        if (CH(h, GENRE) == genres[i]) return 1;
    return 0;
}
static void essai_bruit_vrille(void) {
    srand(9);
    for (int tour = 0; tour < 160; tour++) {
        static const int cartes[] = {0, 14, 16, 17, 18, 19, -1}, genres[] = {0, 1, 4, 5, 9, 10, 11, 15, 54, 55, 2, 43, 3};
        ciel(cartes[rand() % 7]);
        regler(R_VRILLE, rand() % 4 ? 1 + rand() % 2 : 0), regler(R_VRILLE_AILE, rand() % 120), regler(R_VRILLE_OS, rand() & 1), regler(R_VERROU, rand() % 4), regler(R_CASSE, rand() % 3);
        g_convention = rand() & 1 ? 1 : -1, g_espace = rand() % 4 == 0, g_protege = rand() % 8 == 0, g_jeu_tire = rand() & 1, g_fumee_motif = rand() & 1;
        g_retard_fumee = rand() % 3 ? 0 : rand() % 40, g_vrille_toutes = rand() % 3 == 0;
        if (rand() % 6 == 0) g_aide_o[0x490] = 0;
        for (int i = 0; i < 8; i++) {
            Chasseur *h = chasseur(rand() % 3, v3((float)(rand() % 5000) + 300, (float)(rand() % 3000 - 1500), (float)(rand() % 900 - 450)), genres[rand() % 13], rand() % 4 ? 10 + rand() % 90 : rand() % 12);
            const V3 axe = unitaire(v3((float)(rand() % 21 - 10), (float)(rand() % 21 - 10), 1));
            const float a = (float)(rand() % 628) / 200;
            h->pose = g_pose[h->ent].q = (Q4){axe.x * sinf(a), axe.y * sinf(a), axe.z * sinf(a), cosf(a)};
            CH(h, VIE) = 1 + rand() % 60, h->fige = rand() % 10 == 0;
            if (rand() % 3 == 0) modele(plus(g_pose[h->ent].p, v3((float)(rand() % 100 - 50), 0, (float)(rand() % 40))));
            if (rand() % 12 == 0) g_pose[h->ent].p.x = NAN;
            if (rand() % 12 == 0) g_pose[h->ent].s = v3(0, NAN, 1e9f);
            if (rand() % 12 == 0) EC(h->o + 0xf8, uint64_t) = 0;
            if (rand() % 12 == 0) h->o[0x198] = 0;
            if (rand() % 12 == 0) CH(h, CAMP) = 1;
            if (rand() % 12 == 0) h->o[0x496] = 1;
        }
        for (int k = 0; k < 80; k++) {
            Chasseur *h = &g_chasseurs[rand() % g_nchasseurs];
            g_sort.chute = rand() % 4, g_sort.reste = rand() % 4 ? rand() % 60 : 0, g_sort.sens = rand() & 1;
            if (!h->eclate && rand() % 2) {
                if (rand() % 4 == 0) choisir(h, rand() % 3 ? ZONE + rand() % 2 : -1, rand() % 5 == 0, g_ns);   // les deux zones que le mod publie
                const int vie = CH(h, VIE), sens = CH(h, SENS), des_notres = ordinaire(h);
                toucher(h, (float)(rand() % 240 - 120), rand() % 4 ? 1 : rand() % 120, rand() % 10, rand() % 30);
                VOIR(des_notres || (CH(h, VIE) == vie && CH(h, SENS) == sens && !vrille_de(h)), "pas un chasseur ordinaire : rien n'y est écrit");
                VOIR(CH(h, VIE) == vie || (CH(h, VIE) == CH(h, DEGATS) && reglage(R_VRILLE) && vrille_de(h)), "sa vie : celle d'avant, ou les dégâts du coup (%d -> %d)", vie, CH(h, VIE));
            }
            if (rand() % 50 == 0) atomic_store(&g_autre_ms, g_ns / 1000000u);
            if (rand() % 60 == 0 && !h->eclate) eclater(h);   // il disparaît
            if (rand() % 60 == 0) EC(fiche(h->o) + 0x40, int32_t) += 3;   // sa fiche resert
            if (rand() % 80 == 0) regler(R_VRILLE, rand() % 3);
            g_pause = rand() % 15 == 0;
            etapes(1);
            int n = 0;
            for (int i = 0; i < VRILLES; i++) n += g_vrilles[i].vu != 0;
            VOIR(n == retenus() && n <= g_nchasseurs, "la table et son compte : %d, %d", n, retenus());
        }
    }
    g_pause = 0, g_vrille_toutes = 0;
}

int main(void) {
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
    g_ctx = adr(g_vm), g_autre_appel = appel_vrille;
    g_api.log = f_journal, g_api.cfg_get = f_cfg_ailes;
    const char *message = NULL;
    // une fonction qui n'est pas celle attendue, ou un texte : seule cette option est retirée, ou sa fumée, ou l'aile cachée
    g_mem[kFonctions[F_IMPACT_BASE].adresse] ^= 1;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_loup_sur && !g_vrille_sure && !g_vrille_fumee && !g_vrille_os_sure, "autre version : %d %d %d", g_vrille_sure, g_vrille_fumee, g_vrille_os_sure);
    VOIR(dits("is not the expected function") == 1 && dits("fighter spin-outs 0 (smoke 0, wings off 0)") == 1, "dit au départ");
    essai_absente();
    g_mem[kFonctions[F_IMPACT_BASE].adresse] ^= 1, g_mem[kFonctions[F_IMPACT_MOTIF].adresse + 5] ^= 4, g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && !g_vrille_sure, "l'autre gestionnaire : %d", g_vrille_sure);
    g_mem[kFonctions[F_IMPACT_MOTIF].adresse + 5] ^= 4, g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vrille_sure && !g_vrille_fumee && !g_vrille_os_sure, "sans les noms de la fumée et du modèle animé : %d %d %d", g_vrille_sure, g_vrille_fumee, g_vrille_os_sure);
    strcpy((char *)g_mem + NOM_TRAINEE, "enemy_smoke_trail.vscript"), strcpy((char *)g_mem + NOM_ANIMATION, "enemy_animation_controller.vscript");
    g_mem[kFonctions[F_OS].adresse + 9] ^= 2, g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vrille_sure && g_vrille_fumee && !g_vrille_os_sure, "sans la fonction des os : %d %d %d", g_vrille_sure, g_vrille_fumee, g_vrille_os_sure);
    g_mem[kFonctions[F_OS].adresse + 9] ^= 2, g_nrempl = g_nimage = 0, g_ailes = "all";
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vrille_os_sure && g_vrille_toutes, "RECOMP_EXTRAS_WINGS=all : %d %d", g_vrille_os_sure, g_vrille_toutes);
    g_nrempl = g_nimage = 0, g_ailes = "1";
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && !g_vrille_toutes, "une autre valeur : non");
    g_nrempl = g_nimage = g_njournal = 0, g_ailes = NULL;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_loup_sur && g_fumee_sure && g_vrille_sure && g_vrille_fumee && g_vrille_os_sure && !g_vrille_toutes, "chargé : %d %d %d", g_vrille_sure, g_vrille_fumee, g_vrille_os_sure);
    VOIR(dits("fighter spin-outs 1 (smoke 1, wings off 1)") == 1, "dit au départ");
    VOIR(!reglage(R_VRILLE) && reglage(R_VRILLE_AILE) == 50 && !reglage(R_VRILLE_OS), "éteinte au départ");
    int remplaces = 0;
    for (int i = 0; i < g_nrempl; i++) remplaces += g_rempl[i].adresse == fonction(F_IMPACT_MOTIF) || g_rempl[i].adresse == fonction(F_IMPACT_BASE);
    VOIR(remplaces == 2, "les deux gestionnaires sont remplacés (%d)", remplaces);

    essai_eteinte();
    essai_aile();
    essai_taille();
    essai_autres();
    essai_as();
    essai_choisie();
    essai_zones_a_faire();
    essai_regle();
    essai_fumee();
    essai_os();
    essai_places();
    essai_film_voit();
    essai_bruit_vrille();
    printf("vrille : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
