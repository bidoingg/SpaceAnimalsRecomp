// essai_vrille.c : les chasseurs touchés à l'aile, contre le faux jeu d'essai_jeu.c et de faux chasseurs des trois scripts : quel coup
// devient le dernier, de quel côté ils tombent, la règle du roulis apprise du jeu, la fumée tenue à l'aile, l'aile cachée ; et les
// deux ailes que le joueur choisit, verrou tenu, avec leurs marques.
// Les faux chasseurs suivent ce que l'on a lu des scripts (le coup noté par apply_projectile_damage, compté à l'étape suivante ; la
// chute) : ils ne prouvent pas que les vrais font de même.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_vrille essai_vrille.c -lm
//   ASAN_OPTIONS=detect_leaks=0 ./essai_vrille [dossier où écrire des images de l'écran, en .ppm]
#define MODELES_MAX 256   // la liste des modèles animés, coupée bien plus tôt qu'en jeu : le faux jeu n'a pas la place d'en créer 4096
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
static const Mains kTenu = {.boutons = B(SAR_PAD_ZL)};
static Mains g_mains;                               // ce que le joueur tient pendant les étapes : rien, ou le bouton du verrou
static uint8_t *g_autres_o[3];                      // d'autres véhicules que celui du joueur, du même script : leur étape passe par sur_vol aussi
static int g_escorte, g_nautres;                    // combien chaque niveau en reçoit ; combien celui-ci en a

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
    g_nautres = 0;
    remettre();
    VOIR(!atomic_load(&g_vrilles_n), "un autre niveau : il ne reste aucun chasseur d'avant (%d)", atomic_load(&g_vrilles_n));
    g_nchasseurs = g_ntrainees = g_njournal = 0;
    g_mains = kRien;
    memset(&g_os, 0, sizeof g_os);
    g_sort.chute = 2, g_sort.reste = 300, g_sort.sens = 0;
    g_convention = 1, g_roulis_en = g_espace = g_protege = g_jeu_tire = g_fumee_motif = g_retard_fumee = 0;
    atomic_store(&g_autre_ms, 0), atomic_store(&g_vrille_inverse, 0), atomic_store(&g_vrille_verifiee, 0);
    g_vitesse = 0;
    g_aide_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(9, "enemy_helper_singleton", 0, NULL));
    EC(g_aide_o + 0x480, int32_t) = carte, g_aide_o[0x490] = 1;
    for (g_nautres = 0; g_nautres < g_escorte; g_nautres++) {   // chacun son entité, son état, et son script de vol
        const int e = nouvelle_entite(v3(-200, 300 * (float)(g_nautres - 1), 0));
        uint8_t *etat = composant(e, type_de(TYPE_ARWING, "arwing_state", 0, NULL));
        g_autres_o[g_nautres] = composant(e, type_de(1, "script", 0, NULL));
        EC(etat + 0x38, int32_t) = 3, refer(g_autres_o[g_nautres] + 0xa0, etat);
    }
}
// Une étape du jeu : celle d'etape(), et celle de chaque autre véhicule par le même gestionnaire, l'un avant le joueur, les autres après
static void original_autre(SarCpu *c) { (void)c; }
static void etape_escortee(void) {
    if (g_nautres) appeler(F_VOL_ARWING, g_autres_o[0], 0, original_autre);
    g_autre_etape = NULL, etape(), g_autre_etape = etape_escortee;
    for (int i = 1; i < g_nautres; i++) appeler(F_VOL_ARWING, g_autres_o[i], 0, original_autre);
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
static int places_de(const Chasseur *h) {   // combien de places de la table sont à lui
    int n = 0;
    for (int i = 0; i < VRILLES; i++) n += g_vrilles[i].vu && g_vrilles[i].cle.rec == fiche(h->o);
    return n;
}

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
static void etapes(int n) {   // n étapes des ennemis ; le vaisseau du joueur en fait deux pendant ce temps, au ralenti aussi
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < g_nchasseurs; j++) etape_chasseur(&g_chasseurs[j]);
        etape_fumees();
        passer((int)(33.4f / EC(g_appli + 0x148c, float)), g_mains);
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
    // ce que le jeu a choisi en l'abattant, vu à la première passe : wrk3 à 2 ou plus, il culbuterait, remis à 0 ; à 0 ou 1, il roule déjà,
    // laissé. Et time0 n'est remonté que pour les deux autres scripts : à 0 chez un chasseur sur rails (un autre script l'y aurait mis), il
    // reste au jeu, qui le fait éclater à son étape suivante
    static const int chutes[] = {0, 1, 2, 3, 5};
    for (size_t i = 0; i < sizeof chutes / sizeof *chutes; i++)
        for (int reste = 0; reste <= 300; reste += 300) {
            ciel(0);
            regler(R_VRILLE, 2);
            h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 9, 0);
            toucher(h, 40, 1, 0, 10), etape_chasseur(h);
            VOIR(CH(h, MODE) == 3 && CH(h, TEMPS0) == 300, "abattu de ce coup");
            CH(h, CHUTE) = chutes[i], CH(h, TEMPS0) = reste;
            etape();
            VOIR(vrille_de(h) && vrille_de(h)->tombe == 1 && CH(h, CHUTE) == (chutes[i] < 2 ? chutes[i] : 0), "wrk3 %d : %d après la première passe", chutes[i], CH(h, CHUTE));
            VOIR(CH(h, TEMPS0) == reste, "sur rails, time0 n'est pas écrit : %d, il était à %d", CH(h, TEMPS0), reste);
            etapes(2);
            if (reste) VOIR(!h->eclate && penche(h) == 1 && h->tangage == 0 && CH(h, CHUTE) == (chutes[i] < 2 ? chutes[i] : 0), "wrk3 %d : il roule, sans culbuter (%f)", chutes[i], aile_droite(h));
            else VOIR(h->eclate && !retenus(), "time0 à 0 sur rails : il éclate comme le jeu le veut");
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
            VOIR(!cas[i].aile || (vrille_de(h) && vrille_de(h)->cote == (k & 1)), "et du bon côté");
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

// Le joueur fait deux étapes quand l'ennemi en fait une : une fois sur deux, la passe voit le chasseur avant que son étape n'ait
// compté le coup. Il est en vie, le coup attend : il reste retenu, et tombe ensuite comme les autres.
static void essai_attente(void) {
    static const Sorte sortes[] = {{CHASSEUR_MOTIF, 1}, {CHASSEUR_LOUP, 0, 30, 0, 14}, {CHASSEUR_KATINA, 0, 0, 0, 16}};
    for (size_t s = 0; s < 3; s++)
        for (int avant = 1; avant <= 2; avant++)
            for (int cote = 0; cote < 2; cote++) {
                Chasseur *h = de_sorte(sortes[s]);
                g_sort.chute = 2, g_sort.reste = 0, g_sort.sens = cote;   // de lui-même, le jeu le ferait culbuter, ou éclater sans tomber
                toucher(h, kCote[cote] * 40, 1, 0, 10);
                for (int i = 0; i < avant; i++) {
                    etape();
                    VOIR(retenus() == 1 && vrille_de(h) && !vrille_de(h)->tombe && CH(h, COUP) == 1 && CH(h, VIE) == 10, "sorte %d, étape %d du joueur avant la sienne : toujours retenu (%d)", (int)s, i, retenus());
                }
                VOIR(!dits("survived the hit") && !dits("left alone, mode"), "et rien n'en est dit");
                etapes(1);
                VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) < 2 && CH(h, TEMPS0) > 0 && retenus() == 1, "sorte %d : abattu, et il roulera : wrk3 %d, time0 %d", (int)s, CH(h, CHUTE), CH(h, TEMPS0));
                etapes(3);
                VOIR(!h->eclate && penche(h) == cote, "sorte %d : il roule du côté touché (%f)", (int)s, aile_droite(h));
            }
}

// « Picked wing » : l'aile choisie par le joueur, verrou tenu, quel que soit le tir et où qu'il touche. Le verrou est publié ici à
// la main, comme le fait le réticule ; plus bas, essai_zones_choix() le prend pour de bon, d'un coup de stick.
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

// ----------------------------------------------------------------------------------------------- les ailes que l'on choisit

// Comme dans essai_casse.c : le ralenti, un coup de stick droit, les marques, et ce qu'elles ajoutent à l'écran
static void ralentir(void) { passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(300, kTenu); }
static void coup_de_stick(int sens) { passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = sens * 30000}), passer(80, kTenu); }
static Marques marques(void) { Marques m; LIRE(m, g_marques); return m; }
static uint8_t g_ref[HAUT][LARGE][3];
static void peindre_sans(void) { const int r = reglage(R_CASSE); regler(R_CASSE, 0), peindre("vrille-sans"), regler(R_CASSE, r); memcpy(g_ref, g_pix, sizeof g_ref); }
static int teinte(const Suite *s, const Suite *t) {   // entre ces deux points : 1 rouge, 2 jaune, 0 rien. Après peindre_sans() puis peindre().
    const Endroit e = suite_lire(s, g_ns), f = suite_lire(t, g_ns);
    const int x = (int)((e.x + f.x) / 2 * LARGE), y = (int)((e.y + f.y) / 2 * HAUT);
    if (!e.dedans || !f.dedans || x < 0 || x >= LARGE || y < 0 || y >= HAUT) return -1;
    const int r = g_pix[y][x][0] - g_ref[y][x][0], v = g_pix[y][x][1] - g_ref[y][x][1], b = g_pix[y][x][2] - g_ref[y][x][2];
    return r > 40 ? v - b > 25 ? 2 : 1 : 0;
}
// D'un bord à l'autre de ce que les marques ajoutent de rouge à l'écran, en points de l'image
static int large_du_rouge(void) {
    int g = LARGE, d = -1;
    for (int y = 0; y < HAUT; y++)
        for (int x = 0; x < LARGE; x++)
            if (g_pix[y][x][0] - g_ref[y][x][0] > 40) g = x < g ? x : g, d = x > d ? x : d;
    return d - g + 1;
}
static void verrouiller(int casse) {   // le verrou tenu ; les parties montrées au ralenti (1) ou toujours (2)
    regler(R_VERROU, 1), regler(R_RALENTI, 1), regler(R_DUREE, 6), regler(R_CASSE, casse), regler(R_SUIVI, 0), regler(R_PARTIES, 1);
    g_mains = kTenu;
}
// La partie que le verrou tient sur ce vaisseau ; -9 : il est ailleurs, ou nulle part
static int partie_de(const Chasseur *h) { const Verrou v = verrou(); return v.actif && v.cle.rec == fiche(h->o) ? v.cle.partie : -9; }
// Un point de ses ailes, à tant de son milieu vers sa droite : dans ses axes, à sa hauteur de visée
static V3 sur_l_aile(const Chasseur *h, float ecart) {
    const Pose *e = &g_pose[h->ent];
    return plus(plus(e->p, q_tourner(e->q, v3(0, ecart * e->s.y, 0))), v3(0, 0, EC(h->o + 0xa0, float)));
}
static Blesse blesse(const Chasseur *h) { Blesse b; blesse_lire((Cle){fiche(h->o), EC(fiche(h->o) + 0x40, int32_t), -1}, &b); return b; }
static int blesse_connu(const Chasseur *h) { Blesse b; return blesse_lire((Cle){fiche(h->o), EC(fiche(h->o) + 0x40, int32_t), -1}, &b); }
static const Sorte kStarWolf = {CHASSEUR_LOUP, 0, 4, 0, 14};

// Ce vaisseau, seul devant le joueur, verrouillé avec ces réglages : un coup de stick à droite prend-il une de ses ailes ? Et
// combien de marques porte-t-il ? tenu : le bouton du verrou ; ralenti : demandé avant le coup de stick.
typedef struct { int aile, marques, genre; float rayon, ecart; } Offre;
static Offre offre(Sorte s, int mode, int tenu, int casse, int ralenti, int vrille) {
    Chasseur *h = de_sorte(s);
    const Mains m = {.boutons = tenu ? B(SAR_PAD_ZL) : 0};
    regler(R_VERROU, mode), regler(R_RALENTI, 1), regler(R_DUREE, 6), regler(R_CASSE, casse), regler(R_SUIVI, 0), regler(R_VRILLE, vrille);
    passer(300, m);
    if (ralenti) passer(60, (Mains){.boutons = m.boutons | B(SAR_PAD_STICK_R)}), passer(300, m);
    VOIR(partie_de(h) == -1, "verrouillé, et en entier d'abord (%d)", partie_de(h));
    const Marques avant = marques();
    passer(100, (Mains){.boutons = m.boutons, .rx = 30000}), passer(80, m);
    const Verrou v = verrou();
    VOIR(partie_de(h) == -1 || partie_de(h) == ZONE + 1, "à droite : son aile droite, ou rien (%d)", partie_de(h));
    VOIR(marques().n == avant.n, "ses marques ne changent pas quand une aile est choisie (%d, %d)", avant.n, marques().n);
    return (Offre){partie_de(h) >= ZONE, avant.n, avant.n ? avant.m[0].genre : -1, v.rayon, norme(moins(v.p, g_pose[h->ent].p))};
}
// Les deux ailes d'un chasseur de la liste se choisissent quand celles d'un vaisseau de Star Wolf se choisissent, si l'option est
// allumée ; celles de Star Wolf, comme avant, que l'option le soit ou non
static void essai_zones(void) {
    static const Sorte listes[] = {{CHASSEUR_MOTIF, 1}, {CHASSEUR_MOTIF, 9}, {CHASSEUR_MOTIF, 55, 3, 1, 14}, {CHASSEUR_LOUP, 0, 30, 0, 14}, {CHASSEUR_LOUP, 0, 99, 0, 18}, {CHASSEUR_KATINA, 0, 0, 0, 16}};
    static const Sorte autres[] = {
        {CHASSEUR_MOTIF, 3}, {CHASSEUR_MOTIF, 6}, {CHASSEUR_MOTIF, 8}, {CHASSEUR_MOTIF, 12}, {CHASSEUR_MOTIF, 16}, {CHASSEUR_MOTIF, 77},   // nacelles, hors liste
        {CHASSEUR_MOTIF, 1, 4}, {CHASSEUR_MOTIF, 9, 7},                                                                                 // un numéro de Star Wolf
        {CHASSEUR_LOUP, 0, 100, 0, 14}, {CHASSEUR_LOUP, 0, 30, 0, 19}, {CHASSEUR_LOUP, 0, 30, 0, 16}, {CHASSEUR_LOUP, 0, 10, 0, 0},     // un missile ; pas sur une de ses cartes
        {CHASSEUR_KATINA, 0, 0, 0, 14}, {CHASSEUR_KATINA, 0, 0, 2, 16}};                                                                // pas à Katina ; ni ennemi
    for (int mode = 1; mode <= 3; mode += 2)       // le bouton tenu, ou le verrou automatique
        for (int tenu = mode == 1; tenu < 2; tenu++)
            for (int casse = 0; casse < 3; casse++)
                for (int ralenti = 0; ralenti < 2; ralenti++) {
                    const int veut = casse && tenu && (casse == 2 || ralenti);
                    for (int vrille = 0; vrille < 3; vrille++) {
                        const Offre loup = offre(kStarWolf, mode, tenu, casse, ralenti, vrille);
                        VOIR(loup.aile == veut && loup.marques == (veut ? 3 : 0), "Star Wolf, verrou %d tenu %d, parties %d, ralenti %d : %d, %d marques", mode, tenu, casse, ralenti, loup.aile, loup.marques);
                        VOIR(!veut || (loup.rayon == 34 && loup.genre == MARQUE_AILE && fabsf(loup.ecart - sqrtf(10 * 10 + AILE_Y * AILE_Y)) < 0.1f), "ses ailes à lui, où elles étaient : %f, à %f", loup.rayon, loup.ecart);
                        for (size_t i = 0; i < sizeof listes / sizeof *listes; i++) {
                            const Offre o = offre(listes[i], mode, tenu, casse, ralenti, vrille);
                            const int la = veut && vrille;
                            VOIR(o.aile == la && o.marques == (la ? 2 : 0), "chasseur %d, verrou %d tenu %d, parties %d, ralenti %d, option %d : %d, %d marques", (int)i, mode, tenu, casse, ralenti, vrille, o.aile, o.marques);
                            VOIR(!la || (o.rayon == 30 && o.genre == MARQUE_LAME && fabsf(o.ecart - (listes[i].classe == CHASSEUR_MOTIF ? sqrtf(32 * 32 + 1) : 32)) < 0.1f), "son aile : à 32 de son milieu (%f), rayon %f", o.ecart, o.rayon);
                        }
                    }
                }
    // tout le reste, avec tout d'allumé : rien à choisir, rien de marqué
    for (size_t i = 0; i < sizeof autres / sizeof *autres; i++)
        for (int ralenti = 0; ralenti < 2; ralenti++) {
            const Offre o = offre(autres[i], 1, 1, 2 - ralenti, ralenti, 2);
            VOIR(!o.aile && !o.marques, "pas un chasseur %d : ni aile à choisir (%d), ni marque (%d)", (int)i, o.aile, o.marques);
        }
    // la carte ne se lit pas : un chasseur du script « wolf » n'est pas reconnu ; un chasseur sur rails, si
    for (int motif_ = 0; motif_ < 2; motif_++) {
        Chasseur *h = de_sorte(motif_ ? listes[0] : listes[3]);
        verrouiller(2), g_aide_o[0x490] = 4;
        passer(300, kTenu), coup_de_stick(1);
        VOIR(partie_de(h) == (motif_ ? ZONE + 1 : -1) && marques().n == (motif_ ? 2 : 0), "carte illisible, %s : %d", motif_ ? "sur rails" : "wolf", partie_de(h));
    }
    // les fonctions du jeu qu'il y faut n'y sont pas : rien à choisir
    Chasseur *h = de_sorte(listes[0]);
    verrouiller(2), g_vrille_sure = 0;
    passer(300, kTenu), coup_de_stick(1);
    VOIR(partie_de(h) == -1 && !marques().n, "pas sûre : ni aile (%d), ni marque", partie_de(h));
    g_vrille_sure = 1;
    // un ami ne se verrouille pas ; à plusieurs, rien ne se verrouille
    h = de_sorte((Sorte){CHASSEUR_KATINA, 0, 0, 1, 16}), verrouiller(2), passer(300, kTenu), coup_de_stick(1);
    VOIR(partie_de(h) == -9, "un ami de Katina : pas de verrou");
    h = de_sorte(listes[0]), verrouiller(2), h->o[0x496] = 1, passer(300, kTenu), coup_de_stick(1);
    VOIR(partie_de(h) == -9, "un ami sur rails : pas de verrou");
    h = de_sorte(listes[0]), verrouiller(2), passer(300, kTenu), coup_de_stick(1);
    VOIR(partie_de(h) == ZONE + 1, "son aile droite");
    atomic_store(&g_autre_ms, g_ns / 1000000u), passer(100, kTenu);
    VOIR(partie_de(h) == -9 && !marques().n, "à plusieurs : plus de verrou, ni d'aile");
    atomic_store(&g_autre_ms, 0);
    // l'aile choisie le reste quand le ralenti finit, l'autre n'est plus offerte ; l'option ôtée, elle est rendue tout de suite
    for (int cas = 0; cas < 3; cas++) {
        h = de_sorte(listes[cas]), verrouiller(1), regler(R_VRILLE, 1);
        ralentir(), coup_de_stick(-1);
        VOIR(partie_de(h) == ZONE && marques().n == 2, "au ralenti : son aile gauche (%d)", partie_de(h));
        passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(400, kTenu);
        VOIR(partie_de(h) == ZONE && !marques().n && !verrou().perdu, "le ralenti fini : toujours elle (%d), sans marques", partie_de(h));
        if (cas == 0) {
            coup_de_stick(1), coup_de_stick(1);
            VOIR(partie_de(h) == -1, "quittée, hors du ralenti : le vaisseau entier, et l'autre aile ne s'offre pas (%d)", partie_de(h));
            coup_de_stick(-1);
            VOIR(partie_de(h) == -1, "ni celle-là de nouveau (%d)", partie_de(h));
            continue;
        }
        regler(cas == 1 ? R_VRILLE : R_CASSE, 0), passer(20, kTenu);
        VOIR(partie_de(h) == -1 && !verrou().perdu && !marques().n, "l'option ôtée : le verrou revient au vaisseau dans l'étape (%d, perdu %d)", partie_de(h), verrou().perdu);
        toucher(h, -40, 1, 0, 10);
        VOIR(CH(h, VIE) == 24 && !retenus(), "et son aile n'est plus choisie pour le tir");
    }
    // verrou automatique : l'aile choisie en tenant le bouton est rendue avec lui
    h = de_sorte(listes[0]), verrouiller(2), regler(R_VERROU, 3), regler(R_VRILLE, 1);
    passer(300, kRien), coup_de_stick(1);
    VOIR(partie_de(h) == ZONE + 1, "tenu : son aile droite (%d)", partie_de(h));
    passer(200, kRien);
    VOIR(partie_de(h) == -1 && !verrou().perdu && !marques().n, "lâché : le vaisseau entier (%d)", partie_de(h));
    toucher(h, 40, 1, 0, 10);
    VOIR(CH(h, VIE) == 24 && !retenus() && dits("no wing picked") == 1, "pris par le mod de lui-même : aucune aile n'est choisie");
    // de tout près, une aile en plein dans l'axe : le verrou automatique ne la prend pas de lui-même
    for (int cote = -1; cote <= 1; cote += 2) {
        g_pose[h->ent].p = v3(200, 32 * (float)cote, 0), passer(400, kRien);
        VOIR(partie_de(h) == -1, "de tout près, à %d : le vaisseau entier (%d)", 32 * cote, partie_de(h));
    }
}

// Le coup de stick prend l'aile de ce côté de l'écran ; le tir qui suit est pour elle, dans les deux modes, où qu'il touche et quel
// qu'il soit ; abattu, il n'a plus d'aile à choisir, et le verrou passe au suivant
static void essai_zones_choix(void) {
    static const Sorte sortes[] = {{CHASSEUR_MOTIF, 1}, {CHASSEUR_LOUP, 0, 30, 0, 14}, {CHASSEUR_KATINA, 0, 0, 0, 16}};
    static const struct { float ecart; int tir; } coups[] = {{-40, 0}, {0, 0}, {-40, 4}, {500, 7}};   // de l'autre côté, au milieu, d'un tir chargé, d'une bombe loin de lui
    for (size_t s = 0; s < 3; s++)
        for (int mode = 1; mode <= 2; mode++)
            for (int face = 0; face < 2; face++)
                for (int cote = 0; cote < 2; cote++)
                    for (size_t t = 0; t < sizeof coups / sizeof *coups; t++) {
                        Chasseur *h = de_sorte(sortes[s]), *k = chasseur(sortes[s].classe, v3(2600, 900, 0), sortes[s].genre, sortes[s].p_no ? sortes[s].p_no + 1 : 0);
                        verrouiller(2), regler(R_VRILLE, mode);
                        if (face) h->pose = g_pose[h->ent].q = (Q4){0, 0, 0, 1};
                        if (t == 1) g_pose[h->ent].s = v3(2, 2, 2);
                        g_sort.chute = 2, g_sort.reste = 100, g_sort.sens = cote;   // de lui-même, le jeu le ferait tomber autrement
                        passer(300, kTenu);
                        VOIR(partie_de(h) == -1, "le vaisseau entier d'abord (%d)", partie_de(h));
                        const int sens = (cote == 1) != face ? 1 : -1;   // sa droite est à droite de l'écran s'il va comme le joueur ; à gauche s'il vient de face
                        coup_de_stick(sens);
                        VOIR(partie_de(h) == ZONE + cote, "%s, un coup de stick à %s : son aile %s (%d)", face ? "de face" : "de dos", sens > 0 ? "droite" : "gauche", kAiles[cote], partie_de(h));
                        VOIR(norme(moins(verrou().p, sur_l_aile(h, kCote[cote] * 32))) < 0.1f && verrou().rayon == 30, "visée à 32 de son milieu : à %f", norme(moins(verrou().p, sur_l_aile(h, kCote[cote] * 32))));
                        VOIR(tirer(F_LASER, unitaire(v3(1, 0.05f, 0))) < 0.3f, "un tir part vers elle");
                        coup_de_stick(-sens);
                        VOIR(partie_de(h) == -1, "de l'autre côté : le milieu (%d)", partie_de(h));
                        coup_de_stick(-sens);
                        VOIR(partie_de(h) == ZONE + !cote, "encore : l'autre aile (%d)", partie_de(h));
                        coup_de_stick(sens), coup_de_stick(sens);
                        VOIR(partie_de(h) == ZONE + cote && rec_vise() == fiche(h->o), "et retour (%d)", partie_de(h));
                        Vise vu;
                        LIRE(vu, g_vise);
                        VOIR(vu.vie < 0, "une aile n'a pas de jauge : %f", vu.vie);
                        toucher(h, kCote[cote] * coups[t].ecart, 1, coups[t].tir, 10);
                        VOIR(CH(h, VIE) == 10 && CH(h, SENS) == (cote ? 0 : 1) && retenus() == 1 && vrille_de(h) && vrille_de(h)->cote == cote, "mode %d, coup %d : pour l'aile choisie (vie %d, sens %d)", mode, (int)t, CH(h, VIE), CH(h, SENS));
                        VOIR(dits("the wing picked: shot down") == 1 && !blesse_connu(h) && !dits("breakable parts: hit"), "dit au journal, et pas compté comme une aile de Star Wolf");
                        etapes(1);
                        VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) < 2 && CH(h, TEMPS0) > 0, "abattu de ce coup, et il roulera : wrk3 %d, time0 %d", CH(h, CHUTE), CH(h, TEMPS0));
                        VOIR(verrou().actif && !zone(verrou().cle) && !marques().n, "abattu : plus d'aile à choisir (%d), plus de marques (%d)", verrou().cle.partie, marques().n);
                        for (int i = 0; i < 5; i++) {
                            etapes(1);
                            VOIR(penche(h) == cote && !zone(verrou().cle), "étape %d : il roule du côté choisi (%f)", i, aile_droite(h));
                        }
                        VOIR(partie_de(k) == -1 && !verrou().perdu, "le verrou est passé au suivant, en entier (%d)", partie_de(k));
                        VOIR(marques().n == 2 && CH(k, VIE) == 24 && CH(k, SENS) == -1, "qui a ses marques à son tour, et rien d'autre");
                        VOIR(!blesse_connu(h) && !blesse_connu(k) && !dits("breakable parts: hit"), "rien n'en est compté comme à Star Wolf");
                    }
    // « Picked wing », sans aile choisie : rien. Pas de verrou ; le vaisseau entier ; l'aile d'un autre ; et « Any wing hit » : là où le tir touche.
    for (int mode = 1; mode <= 2; mode++)
        for (int cas = 0; cas < 3; cas++)
            for (size_t s = 0; s < 3; s++) {
                Chasseur *h = de_sorte(sortes[s]), *k = chasseur(sortes[s].classe, v3(2500, -400, 0), sortes[s].genre, sortes[s].p_no ? sortes[s].p_no + 1 : 0);
                verrouiller(2), regler(R_VRILLE, mode);
                if (cas == 0) g_mains = kRien;
                passer(300, g_mains);
                if (cas == 2) coup_de_stick(-1);
                VOIR(partie_de(h) == (cas == 0 ? -9 : cas == 1 ? -1 : ZONE), "cas %d : le verrou (%d)", cas, partie_de(h));
                Chasseur *touche = cas == 2 ? k : h;
                toucher(touche, 40, 1, 0, 10);
                if (mode == 1) {
                    VOIR(CH(touche, VIE) == 24 && CH(touche, SENS) == -1 && !retenus() && dits("no wing picked") == 1, "sans aile choisie, cas %d : rien n'est écrit (vie %d)", cas, CH(touche, VIE));
                    etapes(1);
                    VOIR(CH(touche, VIE) == 14 && CH(touche, MODE) == 2 && !retenus(), "les dégâts du jeu : %d", CH(touche, VIE));
                } else {
                    VOIR(CH(touche, VIE) == 10 && vrille_de(touche) && vrille_de(touche)->cote == 1 && dits("a wing: shot down") == 1, "« Any wing hit », cas %d : là où le tir touche", cas);
                    etapes(4);
                    VOIR(CH(touche, MODE) == 3 && penche(touche) == 1, "et il tombe de ce côté");
                }
                VOIR(CH(cas == 2 ? h : k, VIE) == 24 && CH(cas == 2 ? h : k, MODE) == 2, "l'autre n'a rien");
            }
    // au ralenti, comme on le fera : l'aile choisie, le tir, la chute
    for (int cote = 0; cote < 2; cote++) {
        Chasseur *h = de_sorte(sortes[1]);
        verrouiller(1), regler(R_VRILLE, 1);
        g_sort.chute = 1, g_sort.reste = 0, g_sort.sens = cote;
        ralentir(), coup_de_stick(cote ? 1 : -1);
        VOIR(partie_de(h) == ZONE + cote && EC(g_appli + 0x148c, float) < 0.9f, "au ralenti (%f) : son aile %s", EC(g_appli + 0x148c, float), kAiles[cote]);
        toucher(h, 0, 1, 0, 30), etapes(1);
        VOIR(CH(h, MODE) == 3 && CH(h, TEMPS0) == 50 && !zone(verrou().cle) && !marques().n, "abattu : time0 %d, plus d'aile ni de marques", CH(h, TEMPS0));
        etapes(4);
        VOIR(!h->eclate && penche(h) == cote, "il tombe de ce côté (%f)", aile_droite(h));
    }
}

// Leurs marques : une lame par aile, de 14 à 46 de son milieu, rouge ; celle de l'aile choisie bat
static void essai_zones_marques(void) {
    for (int cas = 0; cas < 6; cas++) {   // de dos, de face ; deux fois plus grand ; penché ; les deux autres scripts
        Chasseur *h = de_sorte(cas == 4 ? (Sorte){CHASSEUR_LOUP, 0, 30, 0, 17} : cas == 5 ? (Sorte){CHASSEUR_KATINA, 0, 0, 0, 16} : (Sorte){CHASSEUR_MOTIF, 9});
        verrouiller(1), regler(R_VRILLE, 1 + (cas & 1));
        g_pose[h->ent].p = v3(2500, 150, 60);
        if (cas == 1) h->pose = g_pose[h->ent].q = (Q4){0, 0, 0, 1};
        if (cas == 2) g_pose[h->ent].s = v3(2, 2, 2);
        if (cas == 3) h->pose = g_pose[h->ent].q = q_fois(kMemeSens, (Q4){-sinf(0.3f), 0, 0, cosf(0.3f)});
        passer(300, kTenu);
        VOIR(partie_de(h) == -1 && !marques().n, "sans le ralenti : pas de marques (%d)", marques().n);
        ralentir();
        Marques m = marques();
        VOIR(m.n == 2 && partie_de(h) == -1, "au ralenti : %d marques ; le vaisseau entier d'abord (%d)", m.n, partie_de(h));
        for (int i = 0; i < 2; i++) {
            VOIR(m.m[i].genre == MARQUE_LAME && m.m[i].rouge && m.m[i].vue && !m.m[i].cassee && !m.m[i].choisie, "aile %d : une lame rouge, qui ne bat pas", i);
            for (int j = 0; j < 2; j++) {
                SarCpu c = {{0}};
                float e[3];
                const Endroit la = m.m[i].s[j].b;
                VOIR(projeter(&c, adr(g_vm), sur_l_aile(h, kCote[i] * (j ? 46 : 14)), e) && la.dedans && fabsf(la.x - e[0]) < 1e-4f && fabsf(la.y - e[1]) < 1e-4f,
                     "cas %d, aile %d, %s : à (%f, %f), attendue à (%f, %f)", cas, i, j ? "son bout" : "à la coque", la.x, la.y, e[0], e[1]);
                VOIR(la.r > 0 && la.r < 0.01f, "large de 10 du monde, à l'écran : %f", la.r);
            }
        }
        if (cas == 0) VOIR(m.m[0].s[1].b.x < m.m[0].s[0].b.x && m.m[0].s[0].b.x < m.m[1].s[0].b.x && m.m[1].s[0].b.x < m.m[1].s[1].b.x, "vu de derrière : la gauche à gauche, la droite à droite");
        if (cas == 1) VOIR(m.m[0].s[1].b.x > m.m[0].s[0].b.x && m.m[0].s[0].b.x > m.m[1].s[0].b.x && m.m[1].s[0].b.x > m.m[1].s[1].b.x, "vu de face : sa gauche à droite");
        if (cas == 3) VOIR(m.m[1].s[1].b.y > m.m[1].s[0].b.y && m.m[0].s[1].b.y < m.m[0].s[0].b.y, "penché à droite : le bout de sa droite plus bas, celui de sa gauche plus haut");
        peindre_sans();
        const int sans = g_formes;
        peindre(cas == 0 ? "vrille-1-ailes" : cas == 1 ? "vrille-2-face" : "vrille-ailes");
        VOIR(g_formes == sans + 4, "à l'écran : deux lames et leur contour (%d formes, %d sans elles)", g_formes, sans);
        // de loin, elles s'écartent de son milieu : d'un bout d'aile à l'autre, ce qu'il faut pour les voir (LARGEUR_MIN, pour 1080 de haut)
        const float veut = LARGEUR_MIN * HAUT / 1080;
        if (cas != 2 && cas != 3) VOIR(fabsf((float)large_du_rouge() - veut) < 2.5f, "cas %d, de loin : larges de %d à l'écran, attendu %.1f", cas, large_du_rouge(), veut);
        coup_de_stick(1);
        m = marques();
        const int choisie = partie_de(h) - ZONE;
        VOIR(choisie == (cas != 1) && m.n == 2 && m.m[choisie].choisie && !m.m[!choisie].choisie, "celle de l'aile choisie bat (%d)", choisie);
        peindre(cas == 0 ? "vrille-3-droite" : "vrille-ailes");
        VOIR(g_formes > sans, "toujours à l'écran (%d formes, %d sans elles)", g_formes, sans);
        coup_de_stick(-1);
        // de près, elles sont juste sur le vaisseau : la couleur, à ces endroits
        g_pose[h->ent].p = v3(600, 180, 60), passer(100, kTenu);
        peindre_sans(), peindre(cas == 0 ? "vrille-4-pres" : "vrille-ailes");
        m = marques();
        for (int i = 0; i < 2; i++) VOIR(m.n == 2 && teinte(&m.m[i].s[0], &m.m[i].s[1]) == 1, "à l'écran, l'aile %d est rouge : %d", i, teinte(&m.m[i].s[0], &m.m[i].s[1]));
        // abattu, ou caché : plus de marques
        if (cas & 1) CH(h, MODE) = 3;
        else h->o[0xf4] = 0;
        passer(40, kTenu);
        VOIR(!marques().n, "%s : plus de marques (%d)", cas & 1 ? "abattu" : "caché", marques().n);
        peindre("vrille-ailes");
    }
}

// Un vaisseau de Star Wolf et un chasseur du même script, côte à côte : à chacun ses ailes. Celles de Star Wolf cassent au
// troisième coup, comme avant ; celle du chasseur l'abat, et rien de l'un ne compte pour l'autre.
static void essai_zones_loup(void) {
    for (int mode = 1; mode <= 2; mode++) {
        ciel(14);
        verrouiller(2), regler(R_VRILLE, mode);
        Chasseur *w = chasseur(CHASSEUR_LOUP, v3(2500, 0, 0), 0, 4), *h = chasseur(CHASSEUR_LOUP, v3(2500, -700, 0), 0, 30);
        CH(w, VIE) = 100;
        passer(300, kTenu);
        Marques m = marques();
        VOIR(partie_de(w) == -1 && m.n == 3 && m.m[0].genre == MARQUE_AILE && m.m[1].genre == MARQUE_AILE && m.m[2].genre == MARQUE_MOTEURS && !m.m[0].rouge && !m.m[1].rouge && m.m[2].rouge,
             "Star Wolf : ses ailes en jaune, ses réacteurs en rouge (%d marques)", m.n);
        peindre_sans();
        const int sans = g_formes;
        peindre("vrille-5-star-wolf");
        VOIR(g_formes == sans + 12, "à l'écran : deux ailes à deux lames et deux réacteurs, avec leur contour (%d formes, %d sans elles)", g_formes, sans);
        coup_de_stick(1);
        VOIR(partie_de(w) == ZONE + 1 && verrou().rayon == 34 && verrou().vie == 3 && fabsf(verrou().p.y + AILE_Y) < 0.1f, "son aile droite, à sa place : %f, %d coups", verrou().p.y, verrou().vie);
        // le chasseur, touché pendant ce temps : son aile n'est pas choisie
        toucher(h, 0, 1, 0, 1);
        VOIR(CH(h, VIE) == 24 && CH(h, SENS) == -1 && !retenus(), "l'aile d'un autre : rien pour le chasseur");
        etapes(1);
        for (int i = 0; i < 2; i++) toucher(w, -40, 1, 0, 10), etapes(1);
        VOIR(blesse(w).coups[1] == 2 && !blesse(w).coups[0] && !blesse(w).cassees && verrou().vie == 1, "Star Wolf : deux coups comptés pour son aile droite (%d)", blesse(w).coups[1]);
        VOIR(CH(w, VIE) == 80 && CH(w, SENS) == -1 && CH(w, MODE) == 2 && !retenus() && dits("fighter spin-outs: hit on") == 1,
             "et les dégâts du jeu, rien de plus : vie %d ; seul le coup du chasseur est compté parmi les leurs (%d)", CH(w, VIE), dits("fighter spin-outs: hit on"));
        g_dernier_son = 0;
        toucher(w, 40, 1, 0, 10), etapes(1);
        VOIR(blesse(w).cassees == 2 && CH(w, VIE) == 70 && CH(w, MODE) == 2 && g_dernier_son == g_son_visee[SON_CASSE] && !retenus(), "le troisième la casse, sans l'abattre : vie %d", CH(w, VIE));
        VOIR(partie_de(w) == -1 && !verrou().perdu && dits("breakable parts: hit by shot") == 3, "le verrou revient au vaisseau (%d)", partie_de(w));
        m = marques();
        VOIR(m.n == 3 && m.m[0].genre == MARQUE_AILE && !m.m[0].cassee && m.m[1].cassee && m.m[2].genre == MARQUE_MOTEURS, "ses marques : une aile cassée (%d)", m.n);
        // au chasseur : il est à droite
        coup_de_stick(1);
        VOIR(partie_de(h) == -1, "à droite : le chasseur, en entier (%d)", partie_de(h));
        passer(40, kTenu);
        m = marques();
        VOIR(m.n == 2 && m.m[0].genre == MARQUE_LAME && m.m[1].genre == MARQUE_LAME && m.m[0].rouge && m.m[1].rouge, "ses deux ailes, en rouge (%d marques)", m.n);
        coup_de_stick(1);
        VOIR(partie_de(h) == ZONE + 1 && verrou().rayon == 30, "son aile droite (%d)", partie_de(h));
        // Star Wolf, touché pendant ce temps : l'aile du chasseur n'est pas la sienne
        const Blesse avant = blesse(w);
        toucher(w, 40, 1, 0, 10), etapes(1);
        VOIR(blesse(w).coups[0] == avant.coups[0] && blesse(w).coups[1] == avant.coups[1] && blesse(w).cassees == 2 && CH(w, VIE) == 60 && !retenus(), "l'aile d'un chasseur ne compte pas pour Star Wolf (%d, %d)", blesse(w).coups[0], blesse(w).coups[1]);
        VOIR(dits("not the ship locked by the player") == 1, "dit au journal");
        // le tir sur le chasseur : il est abattu, et rien n'en est compté comme une aile de Star Wolf
        g_sort.chute = 1, g_sort.reste = 0, g_sort.sens = 1;
        toucher(h, -40, 1, 4, 10);
        VOIR(CH(h, VIE) == 10 && vrille_de(h) && vrille_de(h)->cote == 1 && CH(h, SENS) == 0, "le chasseur : son aile droite (vie %d)", CH(h, VIE));
        etapes(3);
        VOIR(CH(h, MODE) == 3 && CH(h, TEMPS0) == 48 && penche(h) == 1, "abattu, il tombe de ce côté : time0 %d", CH(h, TEMPS0));
        VOIR(!blesse_connu(h) && dits("breakable parts: hit by shot") == 4 && blesse(w).cassees == 2 && CH(w, VIE) == 60 && CH(w, MODE) == 2, "Star Wolf n'en a rien su (%d coups dits)", dits("breakable parts: hit by shot"));
        etapes(8);
        m = marques();
        VOIR(partie_de(w) == -1 && m.n == 3 && m.m[2].genre == MARQUE_MOTEURS, "le verrou revient à Star Wolf, avec ses marques (%d, %d)", partie_de(w), m.n);
        // au bord de l'image, de face, ses deux ailes intactes : son milieu vient d'en sortir, celui de ses deux ailes y est encore.
        // Ses marques à lui ne se montrent plus ; celles d'un chasseur ne les remplacent pas.
        ciel(14);
        verrouiller(2), regler(R_VRILLE, mode);
        w = chasseur(CHASSEUR_LOUP, v3(2500, 0, 0), 0, 4);
        passer(300, kTenu);
        VOIR(partie_de(w) == -1 && marques().n == 3, "Star Wolf, de nouveau : ses trois marques (%d)", marques().n);
        const float bord = (2500 + 600 - g_pose[g_ent_vaisseau].p.x) * (21 / 9.0f) * tanf(30 / DEG);   // de l'image du faux jeu, à cette distance
        w->pose = g_pose[w->ent].q = (Q4){0, 0, 0, 1}, g_pose[w->ent].p = v3(2500, bord + 3, 0);
        passer(33, kTenu);
        SarCpu c = {{0}};
        float e[3];
        VOIR(!projeter(&c, adr(g_vm), g_pose[w->ent].p, e) && projeter(&c, adr(g_vm), plus(g_pose[w->ent].p, v3(10, 0, 0)), e), "l'un dehors, l'autre dedans");
        VOIR(partie_de(w) == -1 && !marques().n, "Star Wolf au bord de l'image : aucune marque (%d)", marques().n);
        // un chasseur dont le milieu sort de l'image : plus de marques non plus ; revenu, il les retrouve
        ciel(14);
        verrouiller(2), regler(R_VRILLE, mode);
        h = chasseur(CHASSEUR_LOUP, v3(2500, 0, 0), 0, 30);
        passer(300, kTenu);
        VOIR(partie_de(h) == -1 && marques().n == 2, "le chasseur, de nouveau : ses deux marques (%d)", marques().n);
        g_pose[h->ent].p = v3(2500, bord + 3, 0), passer(33, kTenu);
        VOIR(partie_de(h) == -1 && !marques().n, "le chasseur sorti de l'image : aucune marque (%d)", marques().n);
        g_pose[h->ent].p = v3(2500, bord - 60, 0), passer(33, kTenu);
        VOIR(partie_de(h) == -1 && marques().n == 2, "revenu : ses deux marques (%d)", marques().n);
    }
}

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
    // deux qui tombent ensemble, du même côté ou non : la règle n'est apprise qu'une fois. Le second, dont le sens vient d'être récrit,
    // reprend sa mesure de là : sinon il mesurerait à cheval sur les deux sens, et déferait ce que le premier a appris.
    for (int cas = 0; cas < 8; cas++) {
        const int conv = cas & 1 ? -1 : 1, ca = cas >> 1 & 1, cb = cas >> 2 & 1;
        ciel(0);
        g_convention = conv;
        regler(R_VRILLE, 2);
        g_sort.chute = 0;
        Chasseur *a = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0), *b = chasseur(CHASSEUR_MOTIF, v3(2500, 600, 0), 4, 0), *d = chasseur(CHASSEUR_MOTIF, v3(2500, -600, 0), 5, 0);
        toucher(a, kCote[ca] * 40, 1, 0, 10), g_ns += 1000000, toucher(b, kCote[cb] * 40, 1, 0, 10);
        VOIR(retenus() == 2, "deux à la fois");
        etapes(12);
        VOIR(penche(a) == ca && penche(b) == cb, "cas %d : chacun de son côté (%d et %d, voulus %d et %d)", cas, penche(a), penche(b), ca, cb);
        VOIR(atomic_load(&g_vrille_inverse) == (conv < 0) && dits("roll rule learned") == (conv < 0) && dits("roll rule confirmed") == 1,
             "cas %d : la règle (à l'envers %d), apprise %d fois, confirmée %d fois", cas, atomic_load(&g_vrille_inverse), dits("roll rule learned"), dits("roll rule confirmed"));
        toucher(d, kCote[!ca] * 40, 1, 0, 10), etapes(1);
        for (int i = 0; i < 6; i++) {
            etapes(1);
            VOIR(penche(d) == !ca, "cas %d, le suivant, étape %d : du bon côté (%f)", cas, i, aile_droite(d));
        }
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
            VOIR(!EC(t + 0x40, uint64_t) && t[0x50] == 0x12 && vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_TENUE, "reprise au jeu");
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
        if (fume) VOIR(g_ntrainees == 1 && vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_TENUE && norme(moins(place_de(g_trainees[0]), a_l_aile(h, 0))) < 0.1f, "sur rails : sa fumée à l'aile gauche");
        else VOIR(!g_ntrainees && vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_PERDUE && g_recherches - recherches == 31, "pas de fumée : il n'insiste pas (%d recherches)", g_recherches - recherches);
        if (!fume) VOIR(dits("no smoke found for this one, 0 trails in the game") == 1, "dit au journal, avec leur nombre");
    }
    // une grande bataille : bien d'autres fumées dans le jeu avant la sienne, celles de tous ceux qui tombent. Elle est trouvée parmi
    // elles ; et s'il y en a plus que la liste n'en tient, elle n'y est peut-être pas : le journal dit que la liste est pleine.
    for (int cas = 0; cas < 2; cas++) {
        const int autres = cas ? TRAINEES_MAX : 40;
        ciel(16);
        regler(R_VRILLE, 2);
        g_sort.chute = 0, g_sort.reste = 300;
        Chasseur *k = chasseur(CHASSEUR_KATINA, v3(2500, 900, 0), 0, 0), *h = chasseur(CHASSEUR_KATINA, v3(2500, 0, 0), 0, 0);
        char pleine[96];
        snprintf(pleine, sizeof pleine, "no smoke found for this one, %d or more trails in the game", TRAINEES_MAX);
        for (int i = 0; i < autres; i++) fumee_du_jeu(k);
        toucher(h, 40, 1, 0, 10), etape_chasseur(h);
        uint8_t *t = g_trainees[(g_ntrainees - 1) & 63];
        VOIR(CH(h, MODE) == 3 && g_ntrainees == autres + 1 && EC(t + 0x40, uint64_t) == fiche(h->transf), "abattu : la fumée du jeu, après %d autres", autres);
        etapes(20);
        if (!cas) {
            VOIR(vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_TENUE && !EC(t + 0x40, uint64_t) && norme(moins(place_de(t), a_l_aile(h, 1))) < 0.1f, "%d autres fumées : la sienne à son aile", autres);
            VOIR(!dits("no smoke found"), "et rien de perdu");
        } else {
            VOIR(vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_PERDUE && EC(t + 0x40, uint64_t) == fiche(h->transf), "plus de fumées que la liste n'en tient : la sienne reste au jeu");
            VOIR(dits(pleine) == 1, "et le journal dit que la liste est pleine");
        }
        VOIR(!h->eclate && penche(h) == 1, "il tombe du bon côté (%f)", aile_droite(h));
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
        static const Sorte sortes[] = {{CHASSEUR_MOTIF, 1}, {CHASSEUR_MOTIF, 9}, {CHASSEUR_LOUP, 0, 30, 0, 14}, {CHASSEUR_KATINA, 0, 0, 0, 16},
                                       {CHASSEUR_LOUP, 9, 30, 0, 14}, {CHASSEUR_KATINA, 9, 0, 0, 16}};   // chno 9 chez un autre script : pas un tripode
        for (int s = 0; s < 6; s++) {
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
    // une foule de modèles animés, créés avant le sien ; et, une fois sur deux, un autre tripode de sa formation à 45 de lui. Tant que
    // la liste les tient tous, le sien est trouvé parmi eux. Coupée (MODELES_MAX : ici bien plus tôt qu'en jeu), le sien n'y est
    // peut-être pas : aucun n'est pris, surtout pas celui du voisin, qui perdrait son aile sans avoir été touché ; et le journal le dit.
    for (int cas = 0; cas < 4; cas++) {
        const int autres = cas < 2 ? MODELES_MAX - 6 : MODELES_MAX + 40;
        char coupee[96];
        snprintf(coupee, sizeof coupee, "%d animated models or more in the game: the list is cut, none taken", MODELES_MAX);
        ciel(0);
        regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
        g_sort.chute = 0;
        h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
        Chasseur *voisin = cas & 1 ? chasseur(CHASSEUR_MOTIF, v3(2500, 45, 0), GENRE_TRIPODE, 0) : NULL;
        const int du_voisin = voisin ? modele(v3(2500, 45, 0)) : -1;
        for (int i = 0; i < autres; i++) modele(v3(-5000, 100 * (float)i, 0));
        const int sien = modele(v3(2500, 0, 0));
        toucher(h, 40, 1, 0, 10), etapes(6);
        if (cas < 2) {
            VOIR(g_os.n > 0 && os_entite() == sien && !strcmp(os_dit(), "wing_r_bind"), "%d autres modèles : le sien (%d appels, sur %d)", autres, g_os.n, g_os.n ? os_entite() : -1);
            VOIR(dits("animated models in the game, bone wing_r_bind (0 away)") == 1 && !dits("the list is cut"), "dit au journal");
        } else {
            VOIR(!g_os.n, "plus de modèles que la liste n'en tient : aucun appel (%d, sur %s)", g_os.n, !g_os.n ? "aucun" : os_entite() == du_voisin ? "celui du voisin" : "un autre");
            VOIR(dits(coupee) == 1 && !dits("none near this one"), "et le journal dit que la liste est coupée, une fois");
        }
        VOIR(CH(h, MODE) == 3 && penche(h) == 1, "il tombe du bon côté");
        if (voisin) VOIR(CH(voisin, MODE) == 2 && CH(voisin, VIE) == 24 && CH(voisin, SENS) == -1, "son voisin n'a rien");
    }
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
    VOIR(retenus() == 1 && vrille_de(h) && vrille_de(h)->cote == 0 && CH(h, SENS) == 1, "touché de nouveau, de l'autre côté : une place, la sienne");
    g_protege = 0, g_sort.chute = 2;
    etapes(4);
    VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && penche(h) == 0, "plus protégé : abattu, de ce côté");
    // le même, épargné par son étape, touché de nouveau avant que la passe ne l'ait vu : toujours une seule place, la sienne
    ciel(0);
    regler(R_VRILLE, 2);
    g_protege = 1;
    h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
    toucher(h, 40, 1, 0, 10), etape_chasseur(h);
    VOIR(CH(h, MODE) == 2 && !CH(h, COUP) && retenus() == 1 && places_de(h) == 1, "épargné, et pas encore oublié");
    g_ns += 1000000, toucher(h, -40, 1, 0, 10);
    VOIR(retenus() == 1 && places_de(h) == 1 && vrille_de(h) && vrille_de(h)->cote == 0 && CH(h, SENS) == 1, "touché de nouveau : une seule place (%d), pour l'autre aile", places_de(h));
    etape();
    VOIR(retenus() == 1 && !dits("survived"), "ce coup-là attend son étape : toujours retenu");
    etape_chasseur(h), etape();
    VOIR(CH(h, MODE) == 2 && !retenus() && dits("survived") == 1, "épargné de nouveau : oublié, et dit une fois (%d)", dits("survived"));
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
    // retenu, puis ni en vie ni abattu : le jeu en fait autre chose. Oublié, plus rien n'y est écrit
    for (int mode = 0; mode < 6; mode++)
        for (int tombait = 0; tombait < 2 && mode != 2 && mode != 3; tombait++) {
            ciel(0);
            regler(R_VRILLE, 2);
            g_sort.chute = 0;
            h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
            toucher(h, 40, 1, 0, 10), etapes(2 * tombait);
            VOIR(CH(h, MODE) == 2 + tombait && retenus() == 1, "retenu : %s", tombait ? "il tombe" : "son coup attend");
            CH(h, MODE) = mode, CH(h, SENS) = 7;
            etape();
            VOIR(!retenus() && CH(h, SENS) == 7 && dits("left alone, mode") == 1, "mode %d : oublié (%d), plus rien d'écrit (sens %d)", mode, retenus(), CH(h, SENS));
        }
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

// Un film tient le vaisseau du joueur, ou plus : posé ici à la main, comme le laisse film_etape() (film.h a ses propres essais). Et
// l'étape du vaisseau, avec où rendre sa valeur comme le jeu le donne : rend 1 si le film l'a figée, l'original n'est pas passé.
static void filmer(int oui) {
    prendre();
    g_film.phase = oui, g_film.etat = fiche(g_etat_o), g_film.etat_gen = EC(fiche(g_etat_o) + 0x40, int32_t);
    rendre();
    atomic_store(&g_film_f, oui ? 300 : 0), atomic_store(&g_film_ns, oui ? g_ns : 0);
}
static int etape_figee(void) {
    SarCpu c;
    Valeur r;
    for (int i = 0; i < 31; i++) c.x[i] = 0xaaaa0000u + (uint64_t)i;
    c.x[0] = adr(&g_ctx), c.x[8] = adr(&r), c.sp = 0, c.pc = fonction(F_VOL_ARWING);
    EC(g_vm + 0x18, uint64_t) = adr(g_vaisseau_o);
    g_origine = original_vol, g_original_vu = 0;
    for (int i = g_nrempl - 1; i >= 0; i--)
        if (g_rempl[i].adresse == c.pc) { g_rempl[i].fn(&c); break; }
    return !g_original_vu;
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
    // Et pendant qu'un film tient le vaisseau du joueur : son étape n'a pas lieu, la passe si, avant. Abattu pendant le film, il ne
    // culbute pas, n'éclate pas sur place et ne roule pas de l'autre côté, comme le jeu venait d'en décider : le film le montre tomber
    // du côté de l'aile touchée.
    static const struct { int classe, carte, chute, reste; } cas[] = {{CHASSEUR_MOTIF, 0, 2, 300}, {CHASSEUR_LOUP, 14, 1, 0}, {CHASSEUR_KATINA, 16, 0, 0}};
    for (size_t i = 0; i < sizeof cas / sizeof *cas; i++)
        for (int cote = 0; cote < 2; cote++) {
            ciel(cas[i].carte);
            regler(R_VRILLE, 2);
            g_sort.chute = cas[i].chute, g_sort.reste = cas[i].reste, g_sort.sens = cote, g_jeu_tire = 1;
            h = chasseur(cas[i].classe, v3(2500, 0, 0), 1, 30);
            toucher(h, kCote[cote] * 40, 1, 0, 10);
            filmer(1);
            etape_chasseur(h);
            VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == cas[i].chute && CH(h, TEMPS0) == cas[i].reste && CH(h, SENS) == cote, "cas %d : abattu pendant le film, comme le jeu veut", (int)i);
            VOIR(etape_figee(), "cas %d : le film tient le vaisseau, son étape n'a pas lieu", (int)i);
            VOIR(vrille_de(h) && vrille_de(h)->tombe == 1 && CH(h, CHUTE) < 2 && CH(h, TEMPS0) == (cas[i].reste ? cas[i].reste : 50) && CH(h, SENS) == !cote,
                 "cas %d : la passe a lieu quand même : wrk3 %d, time0 %d, sens %d", (int)i, CH(h, CHUTE), CH(h, TEMPS0), CH(h, SENS));
            for (int k = 0; k < 8; k++) {
                etape_chasseur(h);
                VOIR(etape_figee() && etape_figee() && !h->eclate && penche(h) == cote && h->tangage == 0, "cas %d, étape %d du film : il roule du côté touché (%f)", (int)i, k, aile_droite(h));
            }
            VOIR(vrille_de(h) && vrille_de(h)->tombe == 17, "une passe par étape du joueur, qui n'a pas lieu : %d", vrille_de(h) ? vrille_de(h)->tombe : -1);
            filmer(0);
            VOIR(!etape_figee(), "le film fini : le vaisseau vole");
        }
}

// D'autres véhicules que celui du joueur passent par le même gestionnaire (sur_vol), avant et après lui : la passe n'a lieu qu'à son
// étape à lui. Tout s'y compte en passes : ce qu'on dit au moteur, la patience pour la fumée, les trois essais pour le modèle animé.
static void essai_escorte(void) {
    const int avant = g_escorte;
    g_escorte = 3;
    ciel(0);
    regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
    g_sort.chute = 0;
    Chasseur *h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
    modele(v3(2500, 0, 0));
    toucher(h, 40, 1, 0, 10), etapes(1);
    VOIR(g_nautres == 3 && CH(h, MODE) == 3 && vrille_de(h) && vrille_de(h)->tombe > 0, "il tombe, trois autres véhicules en vol");
    const int passes = vrille_de(h) ? vrille_de(h)->tombe : 0, os = g_os.n, etapes_ = g_etapes;
    etapes(10);
    VOIR(g_etapes - etapes_ >= 19 && vrille_de(h) && vrille_de(h)->tombe - passes == g_etapes - etapes_ && g_os.n - os == g_etapes - etapes_,
         "une passe par étape du joueur : %d passes, %d fois l'os, en %d étapes", vrille_de(h) ? vrille_de(h)->tombe - passes : -1, g_os.n - os, g_etapes - etapes_);
    // l'étape d'un autre véhicule, seule : rien n'est lu ni écrit ; celle du joueur : le sens est redit
    CH(h, SENS) = 7;
    for (int i = 0; i < g_nautres; i++) appeler(F_VOL_ARWING, g_autres_o[i], 0, original_autre);
    VOIR(CH(h, SENS) == 7 && g_os.n - os == g_etapes - etapes_ && g_original_vu, "l'étape d'un autre véhicule : la sienne a lieu, sans passe (sens %d)", CH(h, SENS));
    etape();
    VOIR(CH(h, SENS) == 0 && g_os.n - os == g_etapes - etapes_ + 1, "celle du joueur : une passe (sens %d)", CH(h, SENS));
    // en Landmaster ou en sous-marin, c'est le même gestionnaire : la passe a lieu aussi
    static const int genres[] = {F_VOL_LANDMASTER, F_VOL_SOUSMARIN};
    for (int i = 0; i < 2; i++) {
        ciel(0);
        regler(R_VRILLE, 2);
        g_genre = genres[i], g_sort.chute = 2;
        h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), 1, 0);
        toucher(h, -40, 1, 0, 10), etapes(4);
        VOIR(CH(h, MODE) == 3 && CH(h, CHUTE) == 0 && penche(h) == 0, "véhicule %d : il roule du côté touché (wrk3 %d)", i, CH(h, CHUTE));
        g_genre = F_VOL_ARWING;
    }
    // sa fumée, que les requêtes ne voient qu'après huit étapes des ennemis : seize du joueur, la patience en compte trente
    ciel(14);
    regler(R_VRILLE, 2);
    g_sort.chute = 0, g_sort.reste = 200, g_retard_fumee = 8;
    h = chasseur(CHASSEUR_LOUP, v3(2500, 0, 0), 0, 20);
    toucher(h, 40, 1, 0, 10), etapes(12);
    VOIR(g_ntrainees == 1 && vrille_de(h) && vrille_de(h)->fumee.etat == FUMEE_TENUE && norme(moins(place_de(g_trainees[0]), a_l_aile(h, 1))) < 0.1f && !dits("no smoke found"),
         "une fumée vue tard : attendue, et tenue à son aile (état %d)", vrille_de(h) ? vrille_de(h)->fumee.etat : -1);
    // son modèle animé, trop loin à la première étape du joueur, près de lui à la suivante : les trois essais ne sont pas dépensés d'un coup
    ciel(0);
    regler(R_VRILLE, 2), regler(R_VRILLE_OS, 1);
    g_sort.chute = 0;
    h = chasseur(CHASSEUR_MOTIF, v3(2500, 0, 0), GENRE_TRIPODE, 0);
    const int sien = modele(v3(2500, 500, 0));
    toucher(h, 40, 1, 0, 10), etape_chasseur(h), etape();
    VOIR(CH(h, MODE) == 3 && !g_os.n && vrille_de(h) && vrille_de(h)->tombe == 1 && vrille_de(h)->modele.essais == 1, "première étape du joueur : un essai (%d), rien à moins de 60", vrille_de(h) ? vrille_de(h)->modele.essais : -1);
    g_pose[sien].p = v3(2500, 10, 0);
    etape();
    VOIR(g_os.n == 1 && os_entite() == sien && !dits("none near this one"), "à la suivante, son modèle est là : trouvé (%d appels)", g_os.n);
    g_escorte = avant;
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
        g_escorte = tour & 3;   // seul, ou d'autres véhicules en vol (sans rien changer à ce qui est tiré au sort)
        ciel(cartes[rand() % 7]);
        regler(R_VRILLE, rand() % 4 ? 1 + rand() % 2 : 0), regler(R_VRILLE_AILE, rand() % 120), regler(R_VRILLE_OS, rand() & 1), regler(R_VERROU, rand() % 4), regler(R_CASSE, rand() % 3);
        regler(R_RALENTI, rand() % 3), regler(R_AILE, rand() % 9);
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
            // le verrou pour de bon, des coups de stick, le ralenti : les ailes se choisissent et se marquent au milieu de tout cela
            g_mains = (Mains){.boutons = (rand() % 4 ? B(SAR_PAD_ZL) : 0) | (rand() % 6 ? 0 : B(SAR_PAD_STICK_R)), .rx = rand() % 4 ? 0 : rand() % 65535 - 32767};
            etapes(1);
            int n = 0;
            for (int i = 0; i < VRILLES; i++) n += g_vrilles[i].vu != 0;
            VOIR(n == retenus() && n <= g_nchasseurs, "la table et son compte : %d, %d", n, retenus());
            const Verrou v = verrou();
            const Marques m = marques();
            VOIR(!v.actif || !zone(v.cle) || v.cle.partie < ZONE + 2, "une zone qui n'est pas une aile : %d", v.cle.partie);
            VOIR(m.n >= 0 && m.n <= 3, "%d marques sur un vaisseau", m.n);
            if (k % 40 == 0) peindre("vrille-bruit");
        }
    }
    g_pause = 0, g_vrille_toutes = 0, g_escorte = 0;
}

// Le moteur de mods refuse de remplacer cette fonction-là, et accepte les autres
static uint64_t g_refusee;
static int f_remplacer_sauf(uint64_t a, SarGuestFn fn) { return a != g_refusee && f_remplacer(a, fn); }
static int impacts_remplaces(void) {   // combien de fois sur_impact a pris la place d'une fonction du jeu
    int n = 0;
    for (int i = 0; i < g_nrempl; i++) n += g_rempl[i].fn == sur_impact;
    return n;
}

int main(int n, char **v) {
    g_dossier = n > 1 && *v[1] ? v[1] : NULL;
    g_suivre = 0;   // comme il est construit pour jouer
    g_autre_etape = etape_escortee;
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
    VOIR(!impacts_remplaces(), "et aucun des deux gestionnaires n'est remplacé (%d)", impacts_remplaces());
    essai_absente();
    g_mem[kFonctions[F_IMPACT_BASE].adresse] ^= 1, g_mem[kFonctions[F_IMPACT_MOTIF].adresse + 5] ^= 4, g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && !g_vrille_sure, "l'autre gestionnaire : %d", g_vrille_sure);
    VOIR(!impacts_remplaces(), "aucun des deux n'est remplacé non plus (%d)", impacts_remplaces());
    g_mem[kFonctions[F_IMPACT_MOTIF].adresse + 5] ^= 4, g_nrempl = g_nimage = 0;
    // les deux sont là, mais le second remplacement est refusé : le premier est fait, l'option n'est pas sûre, et il ne fait rien
    g_refusee = fonction(F_IMPACT_BASE), g_api.override_address = f_remplacer_sauf;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_loup_sur && !g_vrille_sure && !g_vrille_fumee && !g_vrille_os_sure, "un remplacement refusé : %d %d %d", g_vrille_sure, g_vrille_fumee, g_vrille_os_sure);
    VOIR(impacts_remplaces() == 1, "un seul des deux gestionnaires est remplacé (%d)", impacts_remplaces());
    essai_absente();
    g_api.override_address = f_remplacer, g_nrempl = g_nimage = 0;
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
    essai_attente();
    essai_choisie();
    essai_zones();
    essai_zones_choix();
    essai_zones_marques();
    essai_zones_loup();
    essai_regle();
    essai_fumee();
    essai_os();
    essai_places();
    essai_film_voit();
    essai_escorte();
    g_escorte = 3;   // et de nouveau, trois autres véhicules en vol : rien n'y change
    essai_aile(), essai_as(), essai_attente(), essai_regle(), essai_fumee(), essai_os(), essai_places(), essai_film_voit();
    g_escorte = 0;
    essai_bruit_vrille();
    printf("vrille : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
