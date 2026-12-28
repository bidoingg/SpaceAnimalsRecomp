// essai_film.c : le film d'un ennemi abattu, contre le faux jeu d'essai_jeu.c, avec en plus ce qu'il lui faut : la caméra du jeu et ce
// que le moteur en montre, des lasers qui volent, des ennemis qui meurent de plusieurs façons et qui tirent sur le joueur.
// Le vaisseau ne bouge pas et n'est pas touché pendant le film, tout ce qui est emprunté au jeu est rendu, le joueur retrouve ses
// commandes et sa vue sans saut ; quoi qu'il arrive entre-temps.
//   gcc -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-function -fsanitize=address,undefined -I ../../../../recomp/runtime -o essai_film essai_film.c -lm
//   ASAN_OPTIONS=detect_leaks=0 ./essai_film [dossier où écrire des images des films, en .ppm [1 à 4 : un quart des essais, pour les lancer ensemble]]
#define main essai_jeu_main
#include "essai_jeu.c"
#undef main

// ------------------------------------------------------------------------------------------------------------ le faux jeu, en plus
static uint8_t *g_cam_o, *g_lentille_o, *g_jauges_o, *g_flou_o;
static int g_ent_lentille;
typedef struct { V3 p; Q4 q; float champ; int32_t id, priorite; int la; } Vue_;
static Vue_ g_vue, g_vue_avant, g_vue_jeu;     // ce que le moteur a retenu à cette étape, à la précédente ; celle du jeu
static int g_vues_nous;                       // combien de fois le film a donné la sienne à cette étape
static int g_cmd, g_flous, g_elans;           // les effets
static int g_un_flou;                         // comme dans le jeu : un seul effet de flou, que sa caméra ne désigne pas
static float g_net;
static int g_jauges = 1, g_evenements;        // les jauges du jeu : montrées ?
static int g_vols, g_pas;                     // étapes du vaisseau, du jeu
static float g_recul_camera = 600;
static int g_inconnus;                        // les effets : le moteur n'en a pas reçu dans le bon ordre

typedef struct { uint8_t *o; int ent; V3 v; float rayon; int tombe, reste, mort; } Bete;
static Bete g_betes[64];
static int g_nbetes;
typedef struct { uint8_t *o; int ent, vivant; } Trait_;
static Trait_ g_traits[512];
static int g_ntraits, g_salves;
static int g_tire, g_jumeaux, g_devie;        // le joueur tire ; deux lasers à la fois ; de travers
static float g_mal;                           // ce que les ennemis lui font à chaque étape
static int g_coups_recus;
static Pose g_places[2][NB];                   // avant, maintenant : pour les images
static Q4 g_q_jeu;                            // la caméra du jeu, où elle regarde
static V3 g_secousse;

static Bete *bete(uint8_t *o, V3 demi, V3 v, int tombe) {
    Bete *b = &g_betes[g_nbetes++];
    b->o = o, b->ent = entite_n(EC(fiche(o) + 8, uint64_t)), b->v = v, b->tombe = tombe, b->reste = -1, b->mort = 0;
    b->rayon = fmaxf(demi.x, fmaxf(demi.y, demi.z));
    boite(b->ent, 0, v3(0, 0, EC(o + 0xa0, float)), demi);
    return b;
}
static Bete *chasseur(V3 p, V3 v, int tombe, int vie) {
    uint8_t *o = motif(p, 1, 1);
    EC(o + 0x348, int32_t) = vie;
    return bete(o, v3(70, 90, 35), v, tombe);
}
static Bete *as_de(V3 p, V3 v, int vie) {
    static const uint32_t peres[] = {0x870ae048, 0x8bea816f};
    uint8_t *o = composant(nouvelle_entite(p), type_de(TYPE_LOUP, "wolf.vscript", 2, peres));
    EC(o + 0x3c, int32_t) = 2, o[0xf4] = 1, EC(o + 0x344, int32_t) = 5, EC(o + 0x348, int32_t) = vie, EC(o + 0xac, float) = 1, EC(o + 0xa0, float) = 1;
    return bete(o, v3(90, 110, 40), v, 0);
}
static void detruire(uint8_t *o) {   // et tout ce que porte son entité : ses boîtes
    const uint64_t e = EC(fiche(o) + 8, uint64_t);
    for (int j = 0; j < g_ncomps; j++) if (EC(g_comps + 0x58 * j + 8, uint64_t) == e) EC(g_comps + 0x58 * j + 0x44, int32_t) = 0;
}
static int vivante(const Bete *b) { return EC(fiche(b->o) + 0x44, int32_t) == -1; }
static void abattre(Bete *b, int par) {   // sa vie est à 0 : il tombe, ou éclate aussitôt
    if (b->reste >= 0 || b->mort) return;
    EC(b->o + 0x348, int32_t) = 0, EC(b->o + 0x3c, int32_t) = 3, EC(b->o + 0x6c, int32_t) = par, b->reste = b->tombe;
    if (par == 1) EC(g_etat_o + 0x6c, int32_t)++;
    if (!b->reste) b->mort = 1, detruire(b->o);
}
static void etape_bete(Bete *b) {
    if (b->mort || !vivante(b)) return;
    V3 *p = &g_pose[b->ent].p;
    if (!g_pause) {
        if (b->reste >= 0) b->v.z -= 6, g_pose[b->ent].q = q_fois((Q4){sinf(0.1f), 0, 0, cosf(0.1f)}, g_pose[b->ent].q);
        *p = plus(*p, fois(b->v, ETAPE));
        if (b->reste >= 0 && b->reste-- == 0) b->mort = 1, detruire(b->o);
    }
    EC(b->o + 0x84, float) = -p->x, EC(b->o + 0x88, float) = -p->y, EC(b->o + 0x8c, float) = p->z;
}
// Un laser : son étape l'avance, et sa boîte va loin devant lui
static void original_projectile(SarCpu *c) {
    (void)c;
    const uint64_t o = instance_courante();
    const int e = entite_n(EC(EC(o + 8, uint64_t) + 8, uint64_t));
    const V3 d = q_avant(g_pose[e].q), de = g_pose[e].p;
    if (g_pause) return;
    g_pose[e].p = plus(de, fois(d, PAS_LASER)), EC(o + 0xc0, float) += PAS_LASER;
    int fini_ = EC(o + 0xc0, float) > LASER_PORTEE;
    for (int i = 0; i < g_nbetes && !fini_; i++) {
        Bete *b = &g_betes[i];
        if (!vivante(b) || EC(b->o + 0x3c, int32_t) != 2) continue;
        const V3 m = moins(g_pose[b->ent].p, de);
        const float s = scalaire(m, d);
        if (s < 0 || s > PAS_LASER + LASER_BOITE + b->rayon || norme(moins(m, fois(d, s))) > b->rayon + 20) continue;
        EC(b->o + 0x348, int32_t) -= EC(g_etat_o + 0x64, int32_t) >= 2 ? 15 : 10, fini_ = 1;
        if (EC(b->o + 0x348, int32_t) <= 0) abattre(b, 1);
    }
    if (fini_) EC(o + 0xcc, uint8_t) = EC(o + 0x40, uint8_t) = 1, EC(EC(o + 8, uint64_t) + 0x44, int32_t) = 0;
}
static void un_laser(V3 de, V3 vers) {
    static Valeur args[4];
    static uint8_t *t;
    if (!t) t = type_de(0x1a5e4, "laser_projectile", 0, NULL);
    const Q4 q = q_vers(moins(vers, de));
    const int avance = 0;
    args[0] = valeur_cible(NULL), args[1] = valeur(6, &de, 12), args[2] = valeur(7, &q, 16), args[3] = valeur(1, &avance, 4);
    appeler(F_LASER, g_arme_o, adr(args), original_tir);
    if (g_ntraits == 512 || g_nents > NB - 4) return;
    Trait_ *x = &g_traits[g_ntraits++];
    x->ent = nouvelle_entite(de), x->vivant = 1;
    memcpy(&g_pose[x->ent].q, g_tir[2].o, 16);
    x->o = composant(x->ent, t), EC(x->o + 0xb4, int32_t) = 1;
}
static V3 g_vise_ou;
static SarCpu g_avant_vol;   // les registres vus par l'étape du vaisseau : ses tirs passent aussi par f_original()
static int g_regard;        // étapes que dure encore une caméra que le jeu force lui-même (request_focus_cam)
static int g_milieu;        // le vaisseau change d'état au milieu de l'étape, après le passage du réticule
static uint64_t g_lus;      // les boutons qu'une étape du jeu a vus
static int g_dessous;       // étapes où la caméra du jeu s'est dessinée sans la nôtre, pendant le retour d'un film
static int jeu_regarde(int etapes) {   // forcée déjà, il y renonce
    if (g_etat_o[0xdf] & 1) return 0;
    g_etat_o[0xdf] = g_etat_o[0xd5] = 1, g_etat_o[0xd8] = 0, g_regard = etapes;
    return 1;
}
static void original_vol_film(SarCpu *c) {
    g_avant_vol = g_avant_original;
    VOIR(!(g_etat_o[0xdf] & 1) || g_regard, "le vaisseau fait une étape avec la caméra forcée par le film (état %d, pause %d)", EC(g_etat_o + 0x38, int32_t), g_pause);
    if (g_pause) return;
    if (g_etat_o[0xdf] & 1) {   // ce qu'en fait le jeu
        EC(g_etat_o + 0x38, int32_t) = 0;
        if (g_regard > 0) g_regard--;
        if (!g_regard) g_etat_o[0xdf] = g_etat_o[0xd5] = 0, g_etat_o[0xd8] = 1, EC(g_etat_o + 0x38, int32_t) = 3;
    }
    original_vol(c);
    g_vols++;
    const V3 p = g_pose[g_ent_vaisseau].p, d = ligne_du_vaisseau();
    if (g_tire && EC(g_etat_o + 0x38, int32_t) == 3 && g_pas % 7 == 0) {
        g_salves++;
        const V3 vers = norme(g_vise_ou) > 0 ? g_vise_ou : plus(p, fois(d, 2400)), cote = fois(a_droite(d), g_jumeaux ? 30 : 0);
        un_laser(plus(plus(p, fois(d, 66)), cote), plus(vers, v3(0, (float)g_devie, 0)));
        if (g_jumeaux) un_laser(moins(plus(p, fois(d, 66)), cote), plus(vers, v3(0, (float)g_devie, 0)));
    }
    // sa caméra le suit, et tremble
    const int dehors = EC(g_etat_o + 0x7c, int32_t) != 1 || g_etat_o[0xdf] & 1;
    g_q_jeu = q_vers(d);
    g_secousse = fois(v3(sinf((float)g_pas), cosf(1.7f * (float)g_pas), sinf(2.3f * (float)g_pas)), 1.5f);
    g_pose[g_ent_lentille].p = plus(plus(p, dehors ? plus(fois(d, -g_recul_camera), v3(0, 0, 150)) : fois(d, 45)), g_secousse), g_pose[g_ent_lentille].q = g_q_jeu;
    g_cam_o[0xe9] = !dehors;
}
// La caméra du jeu se dessine : sa vue, avec sa priorité
static void proposer(Vue_ v) { if (!g_vue.la || v.priorite > g_vue.priorite) g_vue = v, g_vue.la = 1; }
static void original_camera(SarCpu *c) {
    (void)c;
    g_vue_jeu = (Vue_){g_pose[g_ent_lentille].p, g_pose[g_ent_lentille].q, EC(g_lentille_o + 0x44, float), EC(g_lentille_o + 0x3c, int32_t), EC(g_lentille_o + 0x40, int32_t), 1};
    proposer(g_vue_jeu);
}
#define TYPE_DE(i) EC(a1 + 24 * (uint64_t)(i) + 16, uint8_t)
#define NUL(i) (EC(a1 + 24 * (uint64_t)(i) + 17, uint8_t) == 1)
#define REEL(i) EC(a1 + 24 * (uint64_t)(i), float)
#define ENTIER(i) EC(a1 + 24 * (uint64_t)(i), int32_t)
static Vue_ g_demi;   // update_view, en attendant update_projection
static int appel_film(SarCpu *c, uint64_t f) {
    const uint64_t a0 = c->x[0], a1 = c->x[1];
    if (f == kFonctions[F_EVENEMENT].adresse) {
        const uint64_t v = vivant(a1 + 24), l = EC(a1 + 48, uint64_t);
        VOIR(a0 == adr(g_vm) && TYPE_DE(0) == 0xf && !strcmp((char *)(uintptr_t)EC(a1, uint64_t), "handle_signal_hide_full_hud") && TYPE_DE(1) == 0x12 && v && EC(v, uint64_t) == adr(g_jauges_o) &&
             TYPE_DE(2) == 0x15 && EC(l + 8, int32_t) == 1 && EC(l + 12, int32_t) == -16 && TYPE_DE(3) == 3 && !EC(a1 + 72, uint8_t) && EC(EC(l, uint64_t) + 16, uint8_t) == 3, "cacher les jauges : mal fait");
        g_jauges = EC(EC(l, uint64_t), uint8_t) & 1, g_evenements++;
    } else if (f == kFonctions[F_VUE].adresse) {
        VOIR(a0 == adr(g_vm) && instance_courante() == adr(g_lentille_o) && TYPE_DE(0) == 6 && TYPE_DE(1) == 7 && TYPE_DE(2) == 0x10 && TYPE_DE(3) == 0xf && TYPE_DE(4) == 0xf && TYPE_DE(5) == 1 && TYPE_DE(6) == 6 && NUL(6) &&
             TYPE_DE(7) == 6 && NUL(7) && TYPE_DE(8) == 1 && !NUL(0) && !NUL(1) && !NUL(8) && !*(char *)(uintptr_t)EC(a1 + 72, uint64_t) && !*(char *)(uintptr_t)EC(a1 + 96, uint64_t), "update_view : ses arguments");
        g_demi = (Vue_){.id = ENTIER(5), .priorite = ENTIER(8), .la = 1};
        memcpy(&g_demi.p, (void *)(uintptr_t)a1, 12), memcpy(&g_demi.q, (void *)(uintptr_t)(a1 + 24), 16);
        VOIR(fini(g_demi.p) && fabsf(q_scalaire(g_demi.q, g_demi.q) - 1) < 0.001f, "une vue nulle part");
    } else if (f == kFonctions[F_PROJECTION].adresse) {
        VOIR(a0 == adr(g_vm) && TYPE_DE(0) == 1 && !ENTIER(0) && TYPE_DE(1) == 4 && TYPE_DE(2) == 4 && NUL(2) && TYPE_DE(3) == 0x10 && TYPE_DE(4) == 4 && TYPE_DE(5) == 4 && TYPE_DE(6) == 4 && TYPE_DE(7) == 0xf && TYPE_DE(8) == 0xf &&
             TYPE_DE(9) == 1 && TYPE_DE(10) == 1 && ENTIER(9) == g_demi.id && ENTIER(10) == g_demi.priorite && g_demi.la, "update_projection : ses arguments");
        VOIR(NUL(4) == !(g_lentille_o[0x62] & 1) && NUL(5) == NUL(4) && REEL(6) == EC(g_lentille_o + 0x54, float), "les plans de la caméra du jeu");
        g_demi.champ = REEL(1);
        VOIR(g_demi.champ > 15 && g_demi.champ < 90, "champ %f", g_demi.champ);
        proposer(g_demi), g_demi.la = 0, g_vues_nous++;
    } else if (f == kFonctions[F_CMD_DEBUT].adresse) {
        g_inconnus += g_cmd != 0, g_cmd = 1;
        const uint64_t cmd = 0xc0de;
        VOIR(TYPE_DE(0) == 1, "cmdlist_begin");
        rendre_valeur(c, 0x11, &cmd, 8);
    } else if (f == kFonctions[F_CMD_OEIL].adresse) {
        g_inconnus += g_cmd != 1, g_cmd = 2;
        VOIR(EC(a1, uint64_t) == 0xc0de && TYPE_DE(1) == 1 && ENTIER(1) == 0x10, "l'œil : %x", ENTIER(1));
    } else if (f == kFonctions[F_CMD_NET].adresse) {
        g_inconnus += g_cmd != 2, g_flous++, g_net = REEL(2);
        VOIR(EC(a1, uint64_t) == 0xc0de && TYPE_DE(1) == 3 && TYPE_DE(2) == 4 && TYPE_DE(3) == 4 && TYPE_DE(4) == 4 && TYPE_DE(5) == 4 && TYPE_DE(6) == 1 && TYPE_DE(7) == 4 && TYPE_DE(8) == 1 && TYPE_DE(9) == 1 && REEL(2) > 20, "le flou : net à %f", REEL(2));
    } else if (f == kFonctions[F_CMD_ELAN].adresse) {
        g_inconnus += g_cmd != 2, g_elans++;
        VOIR(EC(a1, uint64_t) == 0xc0de && TYPE_DE(1) == 3 && TYPE_DE(2) == 4 && TYPE_DE(3) == 4 && TYPE_DE(4) == 4 && TYPE_DE(5) == 5 && REEL(3) >= 0 && REEL(3) <= 1, "l'élan : %f", REEL(3));
    } else if (f == kFonctions[F_CMD_FIN].adresse) {
        g_inconnus += g_cmd != 2, g_cmd = 0;
    } else if (f == kFonctions[F_TOURNER].adresse) {
        VOIR(a0 == adr(g_vm) && TYPE_DE(0) == 0x13 && TYPE_DE(1) == 7, "tourner une entité");
        memcpy(&g_pose[entite_n(EC(a1, uint64_t))].q, (void *)(uintptr_t)(a1 + 24), 16);
    } else return 0;
    return 1;
}
// L'étape du vaisseau : ce que l'appelant attend en retour, que l'original passe ou non
static void etape_vaisseau(void) {
    SarCpu c;
    Valeur r;
    memset(&r, 0xa5, sizeof r);
    for (int i = 0; i < 31; i++) c.x[i] = 0xaaaa0000u + (uint64_t)i;
    c.x[0] = adr(&g_ctx), c.x[1] = 0, c.x[8] = adr(&r), c.sp = 0, c.pc = g_ici = fonction(g_genre);
    EC(g_vm + 0x18, uint64_t) = adr(g_vaisseau_o);
    g_origine = original_vol_film, g_original_vu = 0;
    const SarCpu avant = c;
    for (int i = 0; i < g_nrempl; i++) if (g_rempl[i].adresse == c.pc) { g_rempl[i].fn(&c); break; }
    static const Valeur zero;
    if (g_original_vu) for (int k = 0; k < 31; k++) VOIR(g_avant_vol.x[k] == avant.x[k], "x%d perdu avant l'original", k);
    else {
        VOIR(!memcmp(&r, &zero, sizeof r), "une étape qui n'a pas lieu ne rend rien");
        VOIR(c.x[19] == avant.x[19] && c.x[28] == avant.x[28], "ses registres");
    }
}
static void etape_film_(void) {   // une étape du jeu, dans son ordre : ce qui passe d'abord ; le vaisseau et ses tirs ; ce qui se dessine
    g_pas++;
    memcpy(g_places[0], g_places[1], sizeof g_places[0]);
    for (int i = 0; i < 2 && !g_pause; i++) {
        float *m = &EC(g_entree_o + 0x118 + 4 * i, float);
        *m += 0.2f * (g_stick[i] - *m), EC(g_entree_o + 0x120 + 4 * i, float) = borne(*m * 60, -60, 60);
    }
    g_physique_prete = 0, EC(g_appli + 0x9f0, uint64_t) = 0, g_lus |= g_vus, g_differe = 1;
    if (vivant((uint64_t)(uintptr_t)&(uint64_t[2]){fiche(g_reticule_o), (uint32_t)EC(fiche(g_reticule_o) + 0x40, int32_t)})) appeler(F_RETICULE, g_reticule_o, 0, NULL);
    g_differe = 0;
    for (int i = 0; i < g_ntraits; i++)
        if (g_traits[i].vivant) appeler(F_PROJECTILE, g_traits[i].o, 0, original_projectile), g_traits[i].vivant = EC(fiche(g_traits[i].o) + 0x44, int32_t) == -1;
    for (int i = 0; i < g_nbetes; i++) etape_bete(&g_betes[i]);
    for (int i = 0; i < g_nattend; i++) *(uint8_t *)(uintptr_t)g_attend[i].ou = g_attend[i].oui;   // les late_tick : ce qui a été écrit se voit
    g_nattend = 0;
    if (g_milieu) EC(g_etat_o + 0x38, int32_t) = g_milieu, g_milieu = 0;
    if (g_mal > 0 && !g_pause && !(g_etat_o[0xd5] & 1)) EC(g_etat_o + 0xac, float) -= g_mal, g_coups_recus++;
    etape_vaisseau();
    g_vue_avant = g_vue, g_vue.la = 0, g_vues_nous = 0;
    if (!g_pause) appeler(F_CAMERA, g_lentille_o, 0, original_camera);
    else g_vue = g_vue_avant;
    if (film_tient(g_ns) && g_film.phase == FILM_RETOUR && !g_vues_nous) g_dessous++;
    VOIR(!g_cmd && !g_inconnus, "les effets : mal ordonnés");
    g_cmd = g_inconnus = 0;
    memcpy(g_places[1], g_pose, sizeof g_places[1]);
}

// ------------------------------------------------------------------------------------------------------------------ des images
typedef struct { float xy[16]; int n; uint32_t c; float loin; } Face;
static Face g_faces[4096];
static int g_nfaces;
static V3 g_oeil, g_f, g_r, g_u;
static float g_k;
static void face(const V3 *q, int n, uint32_t c) {   // coupée devant l'œil
    V3 v[8], w[9];
    int m = 0;
    float loin = 0;
    for (int i = 0; i < n; i++) { const V3 d = moins(q[i], g_oeil); v[i] = v3(scalaire(d, g_f), scalaire(d, g_r), scalaire(d, g_u)), loin += v[i].x / (float)n; }
    for (int i = 0; i < n; i++) {
        const V3 a = v[i], b = v[(i + 1) % n];
        if (a.x > 5) w[m++] = a;
        if ((a.x > 5) != (b.x > 5)) w[m++] = plus(a, fois(moins(b, a), (5 - a.x) / (b.x - a.x)));
    }
    if (m < 3 || g_nfaces == 4096) return;
    Face *x = &g_faces[g_nfaces++];
    x->n = m > 8 ? 8 : m, x->c = c, x->loin = loin;
    for (int i = 0; i < x->n; i++) x->xy[2 * i] = borne(LARGE / 2 + g_k * w[i].y / w[i].x * HAUT, -9e4f, 9e4f), x->xy[2 * i + 1] = borne(HAUT / 2 - g_k * w[i].z / w[i].x * HAUT, -9e4f, 9e4f);
}
static void pave(V3 p, Q4 q, V3 c, V3 d, uint32_t coul) {   // c : son milieu, dans le repère de l'objet
    static const int f[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    static const float clair[6] = {0.62f, 0.75f, 0.70f, 0.85f, 0.5f, 1};
    V3 s[8];
    for (int i = 0; i < 8; i++) s[i] = plus(p, q_tourner(q, plus(c, v3(i & 4 ? d.x : -d.x, i & 2 ? d.y : -d.y, i & 1 ? d.z : -d.z))));
    for (int i = 0; i < 6; i++) {
        V3 v[4];
        uint32_t k = 0xFF000000u;
        for (int j = 0; j < 4; j++) v[j] = s[f[i][j]];
        for (int j = 0; j < 3; j++) k |= (uint32_t)((float)(coul >> (8 * j) & 255) * clair[i]) << (8 * j);
        face(v, 4, k);
    }
}
static int plus_loin(const void *a, const void *b) { const float x = ((const Face *)a)->loin, y = ((const Face *)b)->loin; return x < y ? 1 : x > y ? -1 : 0; }
static Pose pose_vue(int e, float k) { Pose a = g_places[0][e], b = g_places[1][e]; b.p = plus(a.p, fois(moins(b.p, a.p), k)), b.q = q_glisser(a.q, b.q, k); return b; }
static Vue_ vue_vue(float k) {   // ce que le moteur montre entre deux étapes
    Vue_ a = g_vue_avant, b = g_vue;
    if (!a.la || a.id != b.id) return b;
    b.p = plus(a.p, fois(moins(b.p, a.p), k)), b.q = q_glisser(a.q, b.q, k), b.champ = melanger(a.champ, b.champ, k);
    return b;
}
static void photo(const char *nom) {
    if (!g_dossier) return;
    const float k = (float)borne((float)g_reste, 0, 1);
    const Vue_ v = vue_vue(k);
    for (int y = 0; y < HAUT; y++)
        for (int x = 0; x < LARGE; x++) g_pix[y][x][0] = (uint8_t)(60 + 50 * y / HAUT), g_pix[y][x][1] = (uint8_t)(90 + 60 * y / HAUT), g_pix[y][x][2] = (uint8_t)(140 + 60 * y / HAUT);
    g_oeil = v.p, g_f = q_avant(v.q), g_r = q_tourner(v.q, v3(0, 1, 0)), g_u = q_tourner(v.q, v3(0, 0, 1)), g_k = 0.5f / tanf(v.champ / 2 / DEG), g_nfaces = 0;
    for (int i = -12; i <= 24; i++)
        for (int j = -14; j < 14; j++) {
            const float x = 600 * (float)i + 600 * floorf(g_places[1][g_ent_vaisseau].p.x / 600), y = 600 * (float)j;
            const V3 q[4] = {{x, y, -900}, {x + 600, y, -900}, {x + 600, y + 600, -900}, {x, y + 600, -900}};
            const int impair = ((int)floorf(x / 600) + j) & 1;
            face(q, 4, impair ? 0xFF4A6B52u : 0xFF3F5E48u);
        }
    for (int i = 0; i < g_nfaces; i++) g_faces[i].loin += 1e5f;   // le sol d'abord
    if (g_etat_o[0x7c] != 1 || g_etat_o[0xdf] & 1 || v.id != EC(g_lentille_o + 0x3c, int32_t)) {   // le vaisseau : sa caméra du cockpit ne le montre pas
        const Pose s = pose_vue(g_ent_vaisseau, k);
        const Q4 q = q_vers(ligne_du_vaisseau());
        pave(s.p, q, v3(0, 0, 0), v3(66, 11, 9), 0xFFE8E8E8u), pave(s.p, q, v3(15, 0, -6), v3(16, 58, 3), 0xFFD07038u), pave(s.p, q, v3(25, 58, -4), v3(26, 3, 14), 0xFFD07038u), pave(s.p, q, v3(25, -58, -4), v3(26, 3, 14), 0xFFD07038u);
    }
    for (int i = 0; i < g_nbetes; i++) {
        const Bete *b = &g_betes[i];
        const Pose s = pose_vue(b->ent, k);
        if (b->mort) { const float g = 60 + 40 * fminf(8, (float)(g_pas & 15)); pave(s.p, (Q4){0, 0, 0, 1}, v3(0, 0, 0), v3(g / 2, g / 2, g / 2), 0xFF30A0FFu); continue; }
        const uint32_t c = b->reste >= 0 ? 0xFF3060FFu : 0xFF5050B0u;
        pave(s.p, s.q, v3(0, 0, 0), v3(70, 18, 14), c), pave(s.p, s.q, v3(20, 0, 0), v3(22, 90, 5), c), pave(s.p, s.q, v3(40, 0, 20), v3(20, 4, 18), 0xFF404040u);
    }
    for (int i = 0; i < g_ntraits; i++)
        if (g_traits[i].vivant) { const Pose s = pose_vue(g_traits[i].ent, k); pave(s.p, s.q, v3(-150, 0, 0), v3(150, 5, 5), 0xFF60FF80u); }
    for (int i = 0; i < g_nmurs; i++) pave(fois(plus(g_murs[i].a, g_murs[i].b), 0.5f), (Q4){0, 0, 0, 1}, v3(0, 0, 0), fois(moins(g_murs[i].b, g_murs[i].a), 0.5f), 0xFF808890u);
    qsort(g_faces, (size_t)g_nfaces, sizeof *g_faces, plus_loin);
    const SarHudCanvas c = {.size = sizeof c, .width = LARGE, .height = HAUT, .scale = HAUT / 1080.0f, .dt = 0.006f, .fill = d_plein};
    for (int i = 0; i < g_nfaces; i++) d_plein(&c, g_faces[i].xy, g_faces[i].n, g_faces[i].c);
    g_dessin(&c, NULL);
    char chemin[512];
    snprintf(chemin, sizeof chemin, "%s/%s.ppm", g_dossier, nom);
    FILE *f = fopen(chemin, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", LARGE, HAUT), fwrite(g_pix, 1, sizeof g_pix, f), fclose(f);
}

// --------------------------------------------------------------------------------------------------------------- les essais
static const Mains kTenu = {.boutons = B(SAR_PAD_ZL)}, kTire = {.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_A)};
static int phase(void) { Film f; LIRE(f, g_film); return film_tient(g_ns) ? f.phase : 0; }
static Film film(void) { Film f; LIRE(f, g_film); return f; }
static float vitesse(void) { return EC(g_appli + 0x148c, float); }
static Montre montre(void) { Montre m; LIRE(m, g_montre); return m; }

static void scene_film(int dedans) {
    regler(R_FILM, 0), g_mal = 0, g_tire = 0;
    for (int i = 0; g_nents && i < 1000 && phase(); i++) passer(10, kRien);   // celui d'avant se finit
    if (g_nents) passer(900, kRien);
    g_autre_etape = NULL;
    remettre();
    g_regard = g_milieu = g_nattend = 0;
    g_nbetes = g_ntraits = g_salves = g_vols = g_evenements = g_coups_recus = g_jumeaux = g_devie = g_flous = g_elans = 0, g_jauges = 1, g_vise_ou = v3(0, 0, 0), g_corps = 1;
    g_ent_lentille = nouvelle_entite(v3(-600, 0, 150));
    g_cam_o = composant(g_ent_vaisseau, type_de(TYPE_CAMERA, "arwing_player_camera", 0, NULL)), g_lentille_o = composant(g_ent_lentille, type_de(0x10ca1, "local_projection_camera", 0, NULL));
    refer(g_vaisseau_o + 0x130, g_cam_o), refer((uint8_t *)(uintptr_t)EC(g_cam_o + 0x30, uint64_t) + 0x48, g_lentille_o);
    EC(g_lentille_o + 0x44, float) = 45, g_lentille_o[0x60] = 1, EC(g_lentille_o + 0x3c, int32_t) = 7, EC(g_lentille_o + 0x40, int32_t) = 3, EC(g_lentille_o + 0x54, float) = 9000;
    g_jauges_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(TYPE_JAUGES, "hud_root_controller", 0, NULL));
    if (!g_un_flou) {
        uint8_t *autre = composant(nouvelle_entite(v3(0, 0, 0)), type_de(TYPE_FLOU, "arwing_custom_radial_blur", 0, NULL));   // celui d'un autre joueur
        EC(autre + 0x3c, int32_t) = 0x20, refer(autre + 0xa0, autre);
    }
    g_flou_o = composant(nouvelle_entite(v3(0, 0, 0)), type_de(TYPE_FLOU, "arwing_custom_radial_blur", 0, NULL));
    EC(g_flou_o + 0x3c, int32_t) = 0x10;
    if (!g_un_flou) refer(g_flou_o + 0xa0, g_cam_o);
    EC(g_etat_o + 0x7c, int32_t) = dedans, EC(g_etat_o + 0xa8, float) = EC(g_etat_o + 0xac, float) = 255, g_etat_o[0xd8] = 1;
    atomic_store(&g_film_fini, 0), atomic_store(&g_film_ns, 0), atomic_store(&g_autre_ms, 0);
    regler(R_VERROU, 1), regler(R_SUIVI, 0), regler(R_RALENTI, 1), regler(R_DUREE, 5), regler(R_FILM, 3), regler(R_FLECHIR, 20);
    memset(&g_vue, 0, sizeof g_vue), memset(&g_vue_avant, 0, sizeof g_vue_avant);
    g_autre_etape = etape_film_, g_vitesse = 1200;
}
static void au_ralenti(void) { passer(60, (Mains){.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_STICK_R)}), passer(400, kTenu); }
// Rien n'est resté changé
#define RENDU() VOIR(!(g_etat_o[0xd5] & 1) && !(g_etat_o[0xdf] & 1) && g_etat_o[0xd8] & 1 && g_jauges && !film_a_rendre(), "%s : tout est rendu : touchable %d, caméra %d, réticule %d, jauges %d", __func__, !(g_etat_o[0xd5] & 1), g_etat_o[0xdf], g_etat_o[0xd8], g_jauges)

// Suit un film à chaque milliseconde, du début à la fin : ce que l'image montre, et ce que vit le vaisseau
typedef struct {
    int vu, phases[4], ms, vols, coupes, faux, images;
    float bouclier, saut_max, tour_max, visible, taille_min, taille_max, lent_min, lent_max, reserve0, reserve1, dehors;
    V3 place0, place1;
    Prise prise;
    int glisse;
} Bilan;
static Bilan filer(const char *nom, int max_ms, Mains m) {
    Bilan b = {.taille_min = 1e9f, .lent_min = 9};
    Vue_ avant = {0};
    int etape0 = 0, photos = 0, prochaine = 0;
    char dit[128];
    for (int t = 0; t < max_ms; t++) {
        const int p0 = phase();
        passer(1, m);
        const int p = phase();
        const Vue_ v = vue_vue(borne((float)g_reste, 0, 1));
        if (p && !b.vu) b.vu = 1, b.place0 = g_pose[g_ent_vaisseau].p, b.vols = g_vols, b.bouclier = EC(g_etat_o + 0xac, float), b.reserve0 = montre().reserve, etape0 = g_pas, b.prise = film().prise;
        if (b.vu && v.la && avant.la && (p || p0)) {
            const float saut = norme(moins(v.p, avant.p)), tour = ecart_angle(q_avant(v.q), q_avant(avant.q));
            if (saut > 60 || tour > 3) b.coupes++;
            else b.saut_max = fmaxf(b.saut_max, saut), b.tour_max = fmaxf(b.tour_max, tour);
        }
        avant = v;
        if (p) {
            const Film f = film();
            b.phases[p]++, b.ms++, b.glisse = f.glisse;
            b.lent_min = fminf(b.lent_min, vitesse()), b.lent_max = b.phases[p] > 200 ? fmaxf(b.lent_max, vitesse()) : b.lent_max;
            if (p != FILM_RETOUR && g_vues_nous) {   // l'ennemi est-il dans l'image, et de quelle taille ?
                int e = -1;
                for (int i = 0; i < g_nbetes; i++) if (fiche(g_betes[i].o) == f.cle.rec) e = i;
                if (e >= 0) {
                    const V3 q = pose_vue(g_betes[e].ent, borne((float)g_reste, 0, 1)).p, d = moins(q, v.p);
                    const float k = 1 / tanf(v.champ / 2 / DEG), x = scalaire(d, q_avant(v.q)), y = scalaire(d, q_tourner(v.q, v3(0, 1, 0))), z = scalaire(d, q_tourner(v.q, v3(0, 0, 1)));
                    const int la = x > 0 && fabsf(k * y / x) < 0.95f * 21 / 9 && fabsf(k * z / x) < 0.74f;
                    const float taille = k * g_betes[e].rayon / fmaxf(x, 1);
                    b.images++, b.visible += (float)la, b.dehors = fmaxf(b.dehors, x > 0 ? fmaxf(fabsf(k * y / x) / (21 / 9.0f), fabsf(k * z / x)) : 9);
                    if (p == FILM_IMPACT) b.taille_min = fminf(b.taille_min, taille), b.taille_max = fmaxf(b.taille_max, taille);
                }
            }
            if (nom && b.ms >= prochaine) snprintf(dit, sizeof dit, "%s-%02d-%s-%04d", nom, photos++, kPhases[p], b.ms), photo(dit), prochaine += 260;
        } else if (b.vu) break;
    }
    if (nom && b.vu) snprintf(dit, sizeof dit, "%s-%02d-fin", nom, photos++), photo(dit);
    b.vols = g_vols - b.vols, b.place1 = g_pose[g_ent_vaisseau].p, b.bouclier -= EC(g_etat_o + 0xac, float), b.reserve1 = montre().reserve;
    if (b.images) b.visible /= (float)b.images;
    if (getenv("ESSAI_BILAN"))
        printf("%-22s %4d ms (approche %d, impact %d, retour %d %s), %d étapes, genre %d, vitesse %.2f à %.2f, saut %.1f, tour %.2f, visible %.0f%% (au plus loin %.2f), taille %.2f à %.2f, %d coupes\n", nom ? nom : "", b.ms, b.phases[1], b.phases[2], b.phases[3], b.glisse ? "d'un trait" : "coupé",
               g_pas - etape0, b.prise.genre, b.lent_min, b.lent_max, b.saut_max, b.tour_max, 100 * b.visible, b.dehors, b.taille_min, b.taille_max, b.coupes);
    return b;
}
#define JUGER(b, mini, maxi) do { \
    VOIR((b).vu, "%s : pas de film", __func__); \
    VOIR((b).ms >= (mini) && (b).ms <= (maxi), "%s : %d ms", __func__, (b).ms); \
    VOIR(norme(moins((b).place0, (b).place1)) < 45 && (b).vols <= 1, "%s : le vaisseau a bougé de %.1f (%d étapes)", __func__, norme(moins((b).place0, (b).place1)), (b).vols); \
    VOIR((b).bouclier == 0, "%s : touché pendant le film : %.1f", __func__, (b).bouclier); \
    VOIR(fabsf((b).reserve0 - (b).reserve1) < 0.005f, "%s : la réserve est passée de %.3f à %.3f", __func__, (b).reserve0, (b).reserve1); \
    VOIR((b).lent_min >= 0.0999f && (b).lent_max <= 0.91f, "%s : vitesse de %.2f à %.2f", __func__, (b).lent_min, (b).lent_max); \
} while (0)

// Éteint, ou sans le ralenti : rien
static void essai_sans(void) {
    for (int k = 0; k < 2; k++) {
        scene_film(0);
        regler(R_FILM, k ? 3 : 0);
        Bete *b = chasseur(v3(3000, 100, 50), v3(0, 0, 0), 20, 10);
        passer(300, kTenu);
        VOIR(rec_vise() == fiche(b->o), "verrouillé");
        if (!k) au_ralenti();
        g_tire = 1;
        const Bilan r = filer(NULL, 1500, kTire);
        VOIR(b->mort && !r.vu && !g_evenements && !(g_etat_o[0xd5] & 1), "%s : %d, mort %d", k ? "à vitesse normale" : "éteint", r.vu, b->mort);
    }
}
// Suivre le tir, puis attendre à l'ennemi ; il tombe, ou éclate aussitôt
static void essai_suivre_tir(void) {
    static const char *const noms[2][2] = {{"suivre-eclate", "suivre-tombe"}, {"cible-eclate", "cible-tombe"}};
    for (int style = 1; style <= 2; style++)
        for (int tombe = 0; tombe < 2; tombe++) {
            scene_film(0);
            regler(R_FILM_STYLE, style);
            Bete *b = chasseur(v3(4200, 300, 120), v3(500, 120, 0), tombe ? 40 : 0, 10);
            chasseur(v3(5200, -900, 300), v3(0, 200, 0), 0, 1000);
            passer(300, kTenu), au_ralenti();
            VOIR(rec_vise() == fiche(b->o) && fabsf(vitesse() - 0.45f) < 0.01f, "verrouillé, au ralenti : %.2f", vitesse());
            g_tire = g_jumeaux = 1, g_mal = 5;
            const float avant = EC(g_etat_o + 0xac, float);
            VOIR(avant == 255, "pas encore touché");
            EC(g_etat_o + 0xac, float) = 5000;
            const Bilan r = filer(noms[style - 1][tombe], 9000, kTire);
            JUGER(r, 1800, 5400);
            VOIR(r.prise.genre == (style == 1 ? PRISE_SUIVRE : PRISE_CIBLE) && r.phases[FILM_APPROCHE] > 500 && b->mort, "%s : genre %d, approche %d ms", noms[style - 1][tombe], r.prise.genre, r.phases[FILM_APPROCHE]);
            VOIR(r.visible > 0.97f, "l'ennemi est dans l'image : %.0f %%", 100 * r.visible);
            VOIR(r.taille_min > 0.10f && r.taille_max < 0.95f, "à l'impact, il est assez grand : de %.2f à %.2f", r.taille_min, r.taille_max);
            VOIR(r.glisse ? r.coupes == 1 : r.coupes == 2, "une coupe pour y aller, %d en tout (%s)", r.coupes, r.glisse ? "retour d'un trait" : "retour d'une coupe");
            VOIR(g_flous > 10, "le fond est flou : %d", g_flous);
            // il rend la main : le vaisseau repart d'où il était, encore intouchable un moment, puis plus
            const V3 p = g_pose[g_ent_vaisseau].p;
            const float bouclier = EC(g_etat_o + 0xac, float);
            const int pas = g_pas;
            VOIR(g_jauges && g_etat_o[0xd8] & 1 && !(g_etat_o[0xdf] & 1), "les jauges et le réticule sont là");
            passer(300, kTire);
            VOIR(norme(moins(g_pose[g_ent_vaisseau].p, p)) > 50, "il vole de nouveau : %.0f", norme(moins(g_pose[g_ent_vaisseau].p, p)));
            VOIR(EC(g_etat_o + 0xac, float) == bouclier, "encore intouchable juste après");
            VOIR(vitesse() > 0.35f && vitesse() < 0.5f, "au ralenti où il l'avait laissé : %.2f", vitesse());
            while (g_etat_o[0xd5] & 1 && g_pas < pas + 200) passer(5, kTire);
            VOIR(abs(g_pas - pas - FILM_PROTEGE) <= 2, "intouchable %d étapes", g_pas - pas);
            passer(200, kTire);
            VOIR(EC(g_etat_o + 0xac, float) < bouclier, "puis il ne l'est plus");
            RENDU();
        }
}
// Un tir chargé, une bombe, un tir sans verrou : il est déjà mort quand le film commence
static void essai_epave(void) {
    for (int k = 0; k < 6; k++) {
        scene_film(0);
        Bete *b = chasseur(v3(1200 + 700 * (float)k, k & 1 ? 500 : -200, 0), v3(300, 0, 60), k % 3 == 0 ? 0 : 25 * (k % 3), 100);
        passer(300, kTenu), au_ralenti();
        g_mal = 3;
        abattre(b, k == 5 ? 105 : 1);
        char nom[32];
        snprintf(nom, sizeof nom, "epave-%d", k);
        const Bilan r = filer(k < 3 ? nom : NULL, 7000, kTenu);
        JUGER(r, 1200, 4200);
        VOIR(r.prise.genre == PRISE_EPAVE && !r.phases[FILM_APPROCHE] && r.visible > 0.95f, "à côté de l'épave : genre %d, %.0f %%", r.prise.genre, 100 * r.visible);
        g_mal = 0, passer(3000, kTenu);
        RENDU();
    }
    // abattu par un autre, ou qui s'en va : rien
    scene_film(0);
    Bete *b = chasseur(v3(2000, 0, 0), v3(0, 0, 0), 20, 100), *d = chasseur(v3(2500, 300, 0), v3(0, 0, 0), 20, 100);
    passer(300, kTenu), au_ralenti();
    abattre(b, 2), detruire(d->o);
    VOIR(!filer(NULL, 1200, kTenu).vu, "abattu par un équipier : pas de film");
}
// De l'intérieur : le vaisseau se montre pendant le film, et le cockpit est de nouveau là quand on y revient
static void essai_dedans(void) {
    for (int k = 0; k < 2; k++) {
        scene_film(1);
        Bete *b = chasseur(v3(4000, -300, 100), v3(400, 0, 0), 0, k ? 100 : 10);
        passer(300, kTenu), au_ralenti();
        VOIR(rec_vise() == fiche(b->o), "verrouillé");
        if (k) abattre(b, 1);
        else g_tire = 1;
        int dehors = 0, dedans_a_la_fin = 1, sans_lui = 0;
        g_dessous = 0;
        Bilan r = {0};
        for (int t = 0; t < 9000; t++) {
            passer(1, k ? kTenu : kTire);
            const int p = phase();
            if (p) r.vu = 1, r.ms++;
            if (p && p < FILM_RETOUR && g_etat_o[0xdf] & 1) dehors++;
            if (p && g_vue.id == EC(g_lentille_o + 0x3c, int32_t) && (g_etat_o[0xdf] & 1 || g_vues_nous)) dedans_a_la_fin = 0;   // et c'est la sienne : elle seule dessine bien le cockpit
            if (p == FILM_RETOUR && !(g_etat_o[0xdf] & 1) && g_vues_nous) sans_lui++;
            if (r.vu && !p) break;
        }
        VOIR(r.vu && r.ms > 1500 && r.ms < 5500 && dehors > 900 && dedans_a_la_fin, "du cockpit : %d ms, dehors %d ms, la vue du jeu revient avec le cockpit %d", r.ms, dehors, dedans_a_la_fin);
        VOIR(g_dessous >= 3 && sans_lui < 90, "du cockpit : %d étapes de retour par la caméra du jeu, %d ms où le vaisseau n'est plus là et le film encore", g_dessous, sans_lui);
        passer(2500, kTenu);
        RENDU();
        VOIR(EC(g_etat_o + 0x7c, int32_t) == 1, "toujours dans le cockpit");
    }
}
// Le joueur en a assez : B le passe ; les gâchettes, non ; ce qu'il tenait passe toujours
static void essai_boutons(void) {
    for (int k = 0; k < 4; k++) {
        static const uint64_t quoi[] = {B(SAR_PAD_B), B(SAR_PAD_A), B(SAR_PAD_STICK_R), B(SAR_PAD_PLUS)};
        scene_film(0);
        Bete *b = chasseur(v3(3000, 0, 100), v3(0, 0, 0), 60, 100);
        passer(300, kTenu), au_ralenti();
        const Mains tenu = {.boutons = B(SAR_PAD_ZL) | B(SAR_PAD_Y)};
        passer(30, tenu);
        abattre(b, 1);
        while (!phase()) passer(1, tenu);
        passer(300, tenu);
        VOIR(g_vus & B(SAR_PAD_Y), "ce qu'il tenait passe toujours");
        Mains m = tenu;
        m.boutons |= quoi[k];
        passer(100, m);
        VOIR(phase() == FILM_IMPACT, "trop tôt pour le passer : %d", phase());
        VOIR(!!(g_tous & quoi[k]) == (k == 3 || k == 1), "bouton %d : le jeu l'a vu %d", k, !!(g_tous & quoi[k]));
        passer(400, m);
        VOIR(phase() == FILM_IMPACT, "tenu, il ne le passe pas");
        passer(50, tenu), passer(60, m);
        const int passe = phase() == FILM_RETOUR;
        VOIR(passe == (k == 0 || k == 2), "bouton %d : passé %d", k, passe);
        if (!passe) continue;
        passer(450, m);
        VOIR(!phase(), "et vite");
        VOIR(k == 0 ? !(g_vus & quoi[0]) : 1, "encore tenu : le jeu ne le voit pas");
        passer(50, tenu), passer(50, m);
        VOIR(k == 0 ? !!(g_vus & quoi[0]) : 1, "relâché puis pressé : il est au jeu");
        passer(3000, kTenu);
        RENDU();
    }
}
// Un appui bref sur la pause est lu par une étape du jeu, si longues qu'elles soient ; le bouton du tir rapide ne fait rien d'autre
static void essai_brefs(void) {
    int perdus = 0, faits = 0, vrilles = 0;
    for (int k = 0; k < 8; k++) {
        scene_film(0);
        Bete *b = chasseur(v3(3000, 0, 100), v3(0, 0, 0), k & 1 ? 0 : 60, 100);
        passer(300, kTenu), au_ralenti();
        abattre(b, 1);
        while (!phase()) passer(1, kTenu);
        passer(13 * k, kTenu);
        for (int i = 0; i < 9 && phase() && phase() < FILM_RETOUR; i++) {
            const Mains pause = {.boutons = kTenu.boutons | B(SAR_PAD_PLUS)}, rafale = {.boutons = kTenu.boutons | B(SAR_PAD_ZR)};
            passer(230, kTenu), g_lus = 0;
            passer(40 + 10 * (i % 4), pause), passer(200, kTenu);
            if (phase()) faits++, perdus += !(g_lus & B(SAR_PAD_PLUS));
            g_lus = 0, passer(70, rafale), vrilles += !!(g_tous & B(SAR_PAD_ZR));
        }
        regler(R_FILM, 0), passer(3000, kTenu);
    }
    VOIR(faits > 20 && !perdus, "la pause : %d appuis brefs perdus sur %d", perdus, faits);
    VOIR(!vrilles, "le bouton du tir rapide arrive au jeu : %d fois", vrilles);
}
// À la souris, le jeu tire de R et de ZR ; A y est une bombe
static void essai_souris_film(void) {
    static const uint64_t quoi[] = {B(SAR_PAD_R), B(SAR_PAD_ZR), B(SAR_PAD_A), B(SAR_PAD_B)};
    for (int k = 0; k < 4; k++) {
        scene_film(0);
        Bete *b = chasseur(v3(3000, 0, 100), v3(0, 0, 0), 60, 100);
        g_souris = 1, atomic_store(&g_souris_bouge, 1);
        passer(300, kRien), passer(60, (Mains){.boutons = B(SAR_PAD_STICK_R)}), passer(400, kRien);
        abattre(b, 1);
        while (!phase()) passer(1, kRien);
        passer(900, kRien), passer(100, (Mains){.boutons = quoi[k]});
        VOIR((phase() == FILM_RETOUR) == (k > 1), "à la souris, bouton %d : phase %d", k, phase());
        for (int t = 0; t < 6000 && phase(); t++) passer(1, (Mains){.boutons = quoi[k]});
        passer(100, (Mains){.boutons = quoi[k]});
        VOIR(!!(g_vus & quoi[k]) == (k < 2), "tenu jusqu'au retour, bouton %d : le jeu le voit %d", k, !!(g_vus & quoi[k]));
        g_souris = 0, atomic_store(&g_souris_bouge, 0);
        passer(3000, kTenu);
        RENDU();
    }
}
// Un ennemi lancé passe à côté du vaisseau, qui attend : la caméra ne fait pas le tour avec lui
static void essai_croise(void) {
    float pire = 0;
    for (int k = 0; k < 14; k++) {
        scene_film(0);
        regler(R_FILM_LONG, k % 3), regler(R_FILM_STYLE, 1 + k % 2);
        const int loin = k >= 8;   // et une fois touché par le tir que l'on suit
        const float vite = -1200 - 600 * (float)(k % 3);
        Bete *b = chasseur(v3(loin ? 3600 + 500 * (float)(k - 8) : 900 + (1200 - vite) * 0.57f, 60 + 60 * (float)(k % 4), 40), v3(vite, 0, 0), 110, loin ? 10 : 100);
        passer(300, kTenu), au_ralenti();
        if (loin) g_tire = 1;
        else abattre(b, 1);
        const Bilan r = filer(NULL, 9000, loin ? kTire : kTenu);
        VOIR(r.vu && r.phases[FILM_IMPACT] > 300, "un film : %d ms", r.phases[FILM_IMPACT]);
        VOIR(r.coupes <= 2 && r.tour_max < 0.45f, "ennemi lancé %d (genre %d) : la caméra tourne de %.2f degrés par ms, %d coupes", k, r.prise.genre, r.tour_max, r.coupes);
        pire = fmaxf(pire, r.tour_max);
    }
    if (getenv("ESSAI_BILAN")) printf("croisé : au pire %.2f degrés par ms\n", pire);
}
// Il tombe au sol et y éclate : on le voit, d'où que la caméra soit partie
static void essai_au_sol(void) {
    int bas = 0, manques = 0;
    for (int k = 0; k < 40; k++) {
        scene_film(0);
        regler(R_FILM_STYLE, 2);
        const int tir = k >= 24;
        Bete *b = chasseur(v3(2600 + 10 * (float)k, k & 1 ? 200 : -200, 0), v3(200, 0, 0), 48, tir ? 10 : 100);
        g_murs[g_nmurs].a = v3(-9000, -9000, -400), g_murs[g_nmurs++].b = v3(30000, 9000, -140);
        passer(300, kTenu), au_ralenti();
        if (tir) g_tire = 1;
        else abattre(b, 1);
        for (int t = 0; t < 4000 && !phase(); t++) passer(1, kTenu);
        const int dessous = film().prise.phi < 0;
        float vu = -1;
        for (int t = 0; t < 9000 && phase() && phase() < FILM_RETOUR; t++) vu = film().parti, passer(1, tir ? kTire : kTenu);
        bas += dessous, manques += vu < 0.8f;
        VOIR(vu > 0.8f, "au sol %d, d'en %s : l'explosion se voit %.2f s", k, dessous ? "bas" : "haut", vu);
    }
    VOIR(bas >= 4, "il y a des prises d'en bas : %d", bas);
}
// Une coque dont le seul maillage est immense : la caméra serait dedans. Un maillage ordinaire est mesuré du premier coup
static void essai_maillages(void) {
    for (int k = 0; k < 3; k++) {
        scene_film(0);
        uint8_t *o = motif(v3(2600, 0, 100), k == 1 ? 41 : 1, 1), *m = composant(g_nents - 1, type_de(0x91fbbf2a, "enemy_physics_arbitrary_mesh", 0, NULL));
        m[0x64] = 1;
        const V3 milieu = v3(2600, 0, 100), demi = k == 1 ? v3(814, 169, 181) : v3(150, 120, 60);
        table_physique(&m, &milieu, &demi, 1, 50);
        Bete *b = &g_betes[g_nbetes++];
        *b = (Bete){.o = o, .ent = entite_n(EC(fiche(o) + 8, uint64_t)), .rayon = 150, .tombe = 40, .reste = -1};
        EC(o + 0x348, int32_t) = k == 2 ? 10 : 100;
        passer(300, kTenu), au_ralenti();
        if (k == 2) g_tire = 1;
        else abattre(b, 1);
        for (int t = 0; t < 2500 && !phase(); t++) passer(1, k == 2 ? kTire : kTenu);
        VOIR(!!phase() == (k != 1) && (k == 1 || fabsf(film().prise.rayon - 165) < 2), "maillage %d : film %d, rayon %.0f", k, phase(), film().prise.rayon);
        g_tire = 0, passer(6000, kTenu);
        g_physique = 0;
    }
}
// Du cockpit, avec ses écrans : les panneaux du jeu qu'ils remplacent restent cachés d'un bout à l'autre
static void essai_ecrans(void) {
    static const struct { int quel; const char *nom; } pan[] = {{0, "HUD_Top_Left_Panel"}, {6, "HUD_Bottom_Left_Panel"}, {8, "HUD_Bottom_Right_Panel"}};
    scene_film(1);
    for (int k = 0; k < 3; k++) {
        uint8_t *p = composant(nouvelle_entite(v3(0, 0, 0)), type_de(0x1efc502d, "hud_panel_controller", 0, NULL));
        EC(p + 0x5c, int32_t) = pan[k].quel, strcpy((char *)p + 0x60, pan[k].nom);
    }
    regler(R_COCKPIT, 1), memset(g_panneau, -1, sizeof g_panneau);
    Bete *b = chasseur(v3(3000, -300, 100), v3(400, 0, 0), 0, 100);
    passer(300, kTenu), au_ralenti();
    VOIR(!g_panneau[6] && !g_panneau[8], "cachés : %d %d", g_panneau[6], g_panneau[8]);
    abattre(b, 1);
    int vus = 0, film_ = 0;
    for (int t = 0; t < 7000; t++) passer(1, kTenu), film_ += !!phase(), vus += g_panneau[6] || g_panneau[8];
    VOIR(film_ > 1000 && !vus, "un film de %d ms : montrés %d ms", film_, vus);
    regler(R_COCKPIT, 0), passer(300, kTenu);
    VOIR(g_panneau[6] == 1 && g_panneau[8] == 1, "et reviennent sans les écrans");
}
// Il est interrompu : tout revient, et tout de suite
static void essai_interrompu(void) {
    enum { PAUSE, SCENE, MORT, AUTRE, CHARGEMENT, CAMERA, ETEINT, RIEN_DESSINE, A_DEUX, PERDU, REGARD, AU_MILIEU, CAS };
    for (int cas = 0; cas < CAS; cas++)
        for (int quand = 0; quand < 3; quand++) {
            scene_film(quand == 1);
            Bete *b = chasseur(v3(4200, 200, 0), v3(300, 0, 0), 60, 10);
            passer(300, kTenu), au_ralenti();
            g_tire = 1, EC(g_etat_o + 0xac, float) = 3000;
            for (int t = 0; t < 3000 && !phase(); t++) passer(1, kTire);
            VOIR(phase() == FILM_APPROCHE, "commencé : %d", phase());
            if (quand) for (int t = 0; t < 4000 && phase() != (quand == 1 ? FILM_IMPACT : FILM_RETOUR); t++) passer(1, kTire);
            passer(150, kTire);
            VOIR(phase(), "cas %d, %d : il passe encore", cas, quand);
            const int vols = g_vols;
            int refuse = 0;
            uint8_t *ancien = g_etat_o;
            (void)b;
            switch (cas) {
            case PAUSE: g_pause = 1; break;
            case SCENE: EC(g_etat_o + 0x38, int32_t) = 4; break;
            case MORT: EC(g_etat_o + 0xac, float) = 0, EC(g_etat_o + 0x38, int32_t) = 6; break;
            case AUTRE:   // un autre vaisseau, neuf
                g_etat_o = composant(g_ent_vaisseau, (uint8_t *)(uintptr_t)EC(ancien, uint64_t)), EC(fiche(ancien) + 0x44, int32_t) = 0;
                EC(g_etat_o + 0x38, int32_t) = 3, EC(g_etat_o + 0xac, float) = 3000, g_etat_o[0xd8] = 1, refer(g_vaisseau_o + 0xa0, g_etat_o);
                break;
            case CHARGEMENT: EC(fiche(g_reticule_o) + 0x44, int32_t) = 0; break;
            case CAMERA: g_cam_o[0xec] = 1, g_etat_o[0xd5] = 1, g_etat_o[0xd8] = 0; break;   // request_directed_cam
            case ETEINT: regler(R_FILM, 0), regler(R_RALENTI, 0); break;
            case RIEN_DESSINE: g_lentille_o[0x60] = 0; break;
            case A_DEUX: atomic_store(&g_autre_ms, g_ns / 1000000u); break;   // le réticule d'un autre est passé
            case PERDU: g_vaisseau_o[0xb0] = 0; break;   // le vaisseau ne se trouve plus, un moment
            case REGARD: refuse = !jeu_regarde(60); break;
            case AU_MILIEU: g_milieu = 7; break;   // une cinématique, juste avant l'étape du vaisseau
            }
            passer(cas == CHARGEMENT || cas == RIEN_DESSINE ? 1100 : 400, kTire);
            if (cas == AU_MILIEU) VOIR(EC(g_etat_o + 0x38, int32_t) == 7, "cas %d, %d : la cinématique continue : %d", cas, quand, EC(g_etat_o + 0x38, int32_t));
            if (cas == REGARD) VOIR(refuse == (quand == 1), "une caméra forcée du jeu, %d : refusée %d", quand, refuse);
            if (cas != ETEINT && !refuse) VOIR(!phase() && !film_tient(g_ns), "cas %d, %d : arrêté (%d)", cas, quand, phase());
            if (cas == AUTRE || cas == CHARGEMENT || cas == RIEN_DESSINE) VOIR(g_vols > vols + 3, "cas %d, %d : le vaisseau vole", cas, quand);
            if (cas == CAMERA) VOIR(!g_jauges && !(g_etat_o[0xd8] & 1) && !(g_etat_o[0xdf] & 1) && g_etat_o[0xd5] & 1, "pendant la scène du jeu, rien n'est rendu, sauf la vue du dehors : jauges %d, réticule %d, caméra %d, intouchable %d", g_jauges, g_etat_o[0xd8], g_etat_o[0xdf], g_etat_o[0xd5]);
            if (cas == REGARD && !refuse) VOIR(!g_jauges && !(g_etat_o[0xd8] & 1) && g_etat_o[0xdf] & 1 && g_regard, "le jeu montre ce qu'il veut : jauges %d, réticule %d, caméra %d", g_jauges, g_etat_o[0xd8], g_etat_o[0xdf]);
            if (cas == PAUSE || cas == SCENE || cas == MORT || cas == CHARGEMENT || cas == A_DEUX) VOIR(vitesse() == 1, "cas %d, %d : à la vitesse normale : %.2f", cas, quand, vitesse());
            // puis le jeu continue
            g_pause = 0, g_tire = 0, g_vaisseau_o[0xb0] = 0x12;
            if (cas == A_DEUX) atomic_store(&g_autre_ms, 0);
            if (cas == SCENE || cas == MORT || cas == AU_MILIEU) EC(g_etat_o + 0x38, int32_t) = 3, EC(g_etat_o + 0xac, float) = 3000;
            if (cas == CHARGEMENT) g_reticule_o = composant(g_ent_loin, type_de(1, "script", 0, NULL)), refer(g_reticule_o + 0x50, g_vaisseau_o), EC(g_reticule_o + 0x30, uint64_t) = adr(calloc(1, 0x100)),
                                  refer_entite((uint8_t *)(uintptr_t)EC(g_reticule_o + 0x30, uint64_t) + 0x30, g_ent_pres), refer_entite((uint8_t *)(uintptr_t)EC(g_reticule_o + 0x30, uint64_t) + 0x48, g_ent_loin);
            if (cas == CAMERA) passer(500, kTenu), g_cam_o[0xec] = 0, g_etat_o[0xd5] = 0, g_etat_o[0xd8] = 1;
            if (cas == RIEN_DESSINE) g_lentille_o[0x60] = 1;
            const int apres = g_vols;
            passer(6500, kTenu);
            VOIR(g_vols > apres + (refuse ? 60 : 100), "cas %d, %d : il vole : %d étapes", cas, quand, g_vols - apres);
            const int rates = g_rates;
            RENDU();
            if (g_rates > rates) printf("   cas %d, %d\n", cas, quand);
        }
}
// Le jeu le protégeait déjà, puis cesse : le film prend la suite. Deux ennemis à la fois : c'est le sien que l'on voit
static void essai_details(void) {
    for (int k = 0; k < 2; k++) {
        scene_film(0);
        Bete *b = chasseur(v3(2500, 0, 100), v3(0, 0, 0), 40, 100);
        passer(300, kTenu), au_ralenti();
        g_etat_o[0xd5] = 1, abattre(b, 1), passer(300, kTenu);
        VOIR(phase() == FILM_IMPACT, "commencé");
        if (!k) g_etat_o[0xd5] = 0;
        passer(300, kTenu);
        VOIR(g_etat_o[0xd5] & 1, "toujours intouchable");
        while (phase()) passer(5, kTenu);
        if (k) {
            passer(100, kTenu), g_etat_o[0xd5] = 0, passer(100, kTenu);
            VOIR(g_etat_o[0xd5] & 1, "le jeu cesse juste après : encore un moment");
        }
        passer(4000, kTenu);
        RENDU();
    }
    scene_film(0);
    Bete *autre = chasseur(v3(2500, 300, 100), v3(0, 0, 0), 40, 100), *b = chasseur(v3(2700, -300, 100), v3(0, 0, 0), 40, 100);
    passer(300, kTenu), au_ralenti();
    abattre(autre, 2), abattre(b, 1), passer(250, kTenu);
    VOIR(phase() && film().cle.rec == fiche(b->o), "le sien, pas celui de l'équipier");
}
// Le tir est dévié, l'ennemi l'évite : le film s'arrête, sans rien casser
static void essai_survit(void) {
    scene_film(0);
    regler(R_FILM_STYLE, 1);
    Bete *b = chasseur(v3(4200, 0, 100), v3(300, 0, 0), 0, 10);
    passer(300, kTenu), au_ralenti();
    g_tire = 1;
    while (!phase()) passer(1, kTire);
    g_tire = 0;
    b->rayon = 0, g_pose[b->ent].p.z += 900;   // il esquive
    const Bilan r = filer("survit", 7000, kTenu);
    VOIR(r.vu && !b->mort && !r.phases[FILM_IMPACT] && r.ms < 4500, "il a survécu : %d ms, impact %d", r.ms, r.phases[FILM_IMPACT]);
    passer(3000, kTenu);
    RENDU();
}
// Un ennemi qui encaisse trois tirs, sous le tir rapide : pas de film tant qu'un tir n'y suffit pas à lui seul, même si ceux qui sont
// en route l'abattraient avec lui (dans le jeu ils manquent souvent, et le film suivait un tir que l'ennemi encaissait). Puis le film,
// dès le tir qui suffit ; mais d'autres le devancent : la caméra attend près de l'ennemi, elle ne suit pas un tir pour le quitter aussitôt.
static void essai_en_route(void) {
    scene_film(0);
    regler(R_FILM_STYLE, 1);
    Bete *b = chasseur(v3(3600, 0, 100), v3(100, 0, 0), 0, 30);
    passer(300, kTenu), au_ralenti();
    g_tire = 1;
    int avant = 0, apres = 0, suivi = 0;   // des étapes de film : quand il lui restait plus qu'un tir, ensuite, et à la suite d'un tir
    for (int n = 0; !b->mort && n < 3000; n++) {
        const int vie = EC(b->o + 0x348, int32_t);
        passer(1, kTire);
        if (phase() != FILM_APPROCHE) continue;
        if (vie > 10 && EC(b->o + 0x348, int32_t) > 10) avant++;
        else apres++;
        suivi += film().prise.genre == PRISE_SUIVRE;
    }
    VOIR(b->mort, "il finit par tomber");
    VOIR(!avant, "pas de film tant qu'un seul tir ne l'abat pas : %d étapes", avant);
    VOIR(apres > 0, "puis le film, dès le tir qui suffit : %d étapes", apres);
    VOIR(!suivi, "d'autres tirs le devancent : la caméra attend près de l'ennemi, %d étapes à la suite d'un tir", suivi);
    g_tire = 0;
    passer(60, kTenu);
    VOIR(phase() == FILM_IMPACT && film().prise.genre == PRISE_CIBLE, "et l'y voit tomber : phase %d, genre %d", phase(), film().prise.genre);
    passer(4000, kTenu);
    VOIR(!phase(), "et tout film est fini");
    RENDU();
}
// Dans le jeu, l'effet de flou est seul et sa caméra ne le désigne pas : c'est le sien quand même, le fond est flou. À deux sans
// lien (lequel ?), pas de flou, et le film a lieu quand même.
static void essai_un_flou(void) {
    for (int k = 0; k < 2; k++) {
        g_un_flou = 1;
        scene_film(0);
        g_un_flou = 0;
        if (k) {
            uint8_t *autre = composant(nouvelle_entite(v3(0, 0, 0)), type_de(TYPE_FLOU, "arwing_custom_radial_blur", 0, NULL));
            EC(autre + 0x3c, int32_t) = 0x20;
        }
        Bete *b = chasseur(v3(3500, 0, 100), v3(0, 0, 0), 0, 10);
        passer(300, kTenu), au_ralenti();
        abattre(b, 1);
        int film_ = 0;
        for (int t = 0; t < 1500; t++) passer(1, kTenu), film_ += !!phase();
        VOIR(film_ > 50, "le film a lieu : %d étapes", film_);
        VOIR(k ? !g_flous : g_flous > 5, "%s : %d", k ? "deux effets sans lien : pas de flou" : "un seul effet, sans lien : le fond est flou", g_flous);
        passer(5000, kTenu);
        RENDU();
    }
}
// À bout de portée, un tir n'est pas sûr (dans le jeu, à 6100 en zone ouverte, il s'est éteint un pas avant l'ennemi et la caméra
// l'attendait) : pas de film avant que l'ennemi tombe. De plus près, la caméra suit le tir comme avant.
static void essai_bout_de_portee(void) {
    for (int k = 0; k < 2; k++) {
        scene_film(0);
        regler(R_FILM_STYLE, 1);
        Bete *b = chasseur(v3(k ? 4000 : 4900, 0, 100), v3(k ? 60 : 1200, 0, 0), 0, 10);   // de loin, il file aussi vite que le vaisseau : l'écart reste
        passer(300, kTenu), au_ralenti();
        g_tire = 1;
        int approche = 0, suivi = 0, epave = 0;
        const int tirs = g_salves;
        const float loin = norme(moins(g_pose[b->ent].p, g_pose[g_ent_vaisseau].p));
        for (int n = 0; !b->mort && n < 6000; n++) passer(1, kTire), approche += phase() == FILM_APPROCHE, suivi += phase() == FILM_APPROCHE && film().prise.genre == PRISE_SUIVRE;
        g_tire = 0;
        VOIR(g_salves > tirs && b->mort, "il tire, de %.0f, et l'abat", loin);
        VOIR(k ? loin < 4000 && suivi > 300 : loin > 4700 && loin < 5100 && !approche, "%s : de %.0f, %d ms d'approche, %d à la suite du tir", k ? "de plus près, le tir est suivi" : "à bout de portée, pas de film qui attend", loin, approche, suivi);
        for (int t = 0; t < 600; t++) passer(1, kTenu), epave += phase() == FILM_IMPACT && film().prise.genre == (k ? PRISE_SUIVRE : PRISE_EPAVE);
        VOIR(epave > 200, "%s : %d ms", k ? "et l'impact, de la même prise" : "l'épave se filme quand elle vient", epave);
        passer(5000, kTenu);
        VOIR(!phase(), "et tout film est fini");
        RENDU();
    }
}
// Un mur entre les places et l'ennemi : une autre place, ou pas de film ; un mur qui arrive : il se finit
static void essai_murs(void) {
    int vus = 0, bouches = 0;
    for (int k = 0; k < 12; k++) {
        scene_film(0);
        const float y = k & 1 ? 1 : -1;
        Bete *b = chasseur(v3(3500, 0, 0), v3(0, 0, 0), 30, 100);
        g_murs[g_nmurs].a = v3(2500, fminf(130 * y, 200 * y), -900), g_murs[g_nmurs++].b = v3(4500, fmaxf(130 * y, 200 * y), 900);   // une paroi, juste à côté de lui
        if (k > 5) g_murs[g_nmurs].a = v3(2500, -900, 130), g_murs[g_nmurs++].b = v3(4500, 900, 190);                                 // un plafond
        passer(300, kTenu), au_ralenti();
        abattre(b, 1);
        int dans = 0;
        for (int t = 0; t < 6000; t++) {
            passer(1, kTenu);
            const int p = phase();
            if (!p || p == FILM_RETOUR || !g_vues_nous) continue;
            vus++;
            V3 ou;
            uint64_t qui;
            const int c = g_corps;
            g_corps = 0;
            if (heurter(g_vue.p, g_betes[0].mort ? film().cible : g_pose[b->ent].p, &ou, &qui)) dans++;
            g_corps = c;
        }
        bouches += dans;
        VOIR(dans < 400, "paroi %d : cachée %d ms", k, dans);
        RENDU();
    }
    VOIR(vus > 3000, "il y a des films malgré les parois : %d ms, dont %d derrière", vus, bouches);
}
// Lesquels, combien souvent
static void essai_choix(void) {
    int n[4] = {0}, serie = 0, pire = 0;
    for (int r = 1; r <= 3; r++) {
        for (int k = 0; k < 40; k++) {
            scene_film(0);
            regler(R_FILM, r);
            Bete *b = chasseur(v3(2500, 0, 100), v3(0, 0, 0), 0, 100);
            passer(200, kTenu), au_ralenti();
            abattre(b, 1), passer(250, kTenu);
            const int oui = phase() != 0;
            n[r] += oui;
            if (r == 1) serie = oui ? 0 : serie + 1, pire = serie > pire ? serie : pire;
        }
    }
    VOIR(n[1] > 8 && n[1] < 30 && n[2] > n[1] - 4 && n[2] < 39 && n[3] == 40, "sur 40 : parfois %d, souvent %d, toujours %d", n[1], n[2], n[3]);
    VOIR(pire <= 3, "jamais plus de trois de suite sans : %d", pire);
    // un as de Star Wolf : toujours ; un boss, un allié, un astéroïde : jamais
    int as = 0;
    for (int k = 0; k < 8; k++) {
        scene_film(0), regler(R_FILM, 1);
        Bete *b = as_de(v3(2500, 0, 100), v3(300, 0, 0), 60);
        passer(200, kTenu), au_ralenti();
        abattre(b, 1), passer(250, kTenu), as += phase() != 0;
    }
    VOIR(as == 8, "Star Wolf : %d sur 8", as);
    for (int k = 0; k < 4; k++) {
        scene_film(0);
        uint8_t *o = k == 0 ? ennemi(0x1c91c4bb, "enemy_boss_base", v3(2500, 0, 100), 1) : motif(v3(2500, 0, 100), k == 1 ? 13 : 1, k == 3 ? 0 : 1);
        if (k == 2) o[0x496] = 1;
        Bete *b = bete(o, v3(100, 100, 100), v3(0, 0, 0), 0);
        passer(200, kTenu), au_ralenti();
        abattre(b, 1), passer(250, kTenu);
        VOIR(!phase(), "sorte %d : pas de film", k);
    }
    // jamais deux coup sur coup, sauf « toujours », et là encore il reste du temps entre deux
    scene_film(0);
    for (int k = 0; k < 6; k++) chasseur(v3(2500 + 300 * (float)k, 200 * (float)k - 500, 100), v3(0, 0, 0), 0, 100);
    passer(300, kTenu), au_ralenti();
    int films = 0, avant = 0;
    uint64_t fin = 0;
    float ecart = 99;
    for (int t = 0; t < 14000; t++) {
        passer(1, kTenu);
        const int p = phase() != 0;
        if (!p && t % 500 == 0) for (int i = 0; i < 6; i++) if (!g_betes[i].mort) { abattre(&g_betes[i], 1); break; }
        if (p && !avant) { films++; if (fin) ecart = fminf(ecart, (float)(g_ns - fin) * 1e-9f); }
        if (!p && avant) fin = g_ns;
        avant = p;
    }
    VOIR(films >= 1 && films <= 3 && ecart > 2.4f, "%d films, %.1f s entre deux", films, ecart);
}
// Ce qu'il lui faut du jeu n'est pas là : il s'efface, en entier ou en partie
static void essai_versions(void) {
    static const struct { int f, sur, tir, flou; } cas[] = {{F_VUE, 0, 0, 0}, {F_PROJECTION, 0, 0, 0}, {F_PROJECTILE, 1, 0, 1}, {F_TOURNER, 1, 0, 1}, {F_CMD_NET, 1, 1, 0}, {F_CMD_FIN, 1, 1, 0}, {F_NB, 1, 1, 1}};
    const char *message = NULL;
    for (size_t i = 0; i < sizeof cas / sizeof *cas; i++) {
        if (cas[i].f < F_NB) g_mem[kFonctions[cas[i].f].adresse] ^= 1;
        g_nrempl = g_nimage = 0;
        VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_ralenti_sur && g_film_sur == cas[i].sur && g_film_tir_sur == cas[i].tir && g_film_flou_sur == cas[i].flou, "version %d : %d %d %d", (int)i, g_film_sur, g_film_tir_sur, g_film_flou_sur);
        if (cas[i].f < F_NB) g_mem[kFonctions[cas[i].f].adresse] ^= 1;
        if (i == 0 || i == 4) {   // et il fait ce qu'il peut
            scene_film(0);
            Bete *b = chasseur(v3(2500, 0, 100), v3(0, 0, 0), 0, 100);
            passer(200, kTenu), au_ralenti(), abattre(b, 1), passer(250, kTenu);
            VOIR(!!phase() == cas[i].sur && !g_flous, "version %d : film %d, flous %d", (int)i, phase(), g_flous);
            passer(4000, kTenu);
        }
    }
    VOIR(!kReglages[R_FILM].defaut, "éteint au départ");
}
// Au hasard, longtemps : tout ce qui peut arriver, à n'importe quel moment. Un film ne laisse jamais rien derrière lui.
static void essai_bruit_film(int mondes) {
    int films = 0, blesse = 0, longs = 0;
    for (int monde = 0; monde < mondes; monde++) {
        scene_film(rand() % 3 == 0);
        regler(R_FILM_STYLE, rand() % 3), regler(R_FILM_LONG, rand() % 3), regler(R_FILM_FLOU, rand() & 1), regler(R_DUREE, rand() % 7), regler(R_VITESSE, 20 + rand() % 61);
        for (int i = 0; i < 9; i++) {
            const V3 p = v3(1200 + (float)(rand() % 4500), (float)(rand() % 2400 - 1200), (float)(rand() % 900 - 200)), v = v3((float)(rand() % 1500), (float)(rand() % 800 - 400), (float)(rand() % 200 - 100));
            if (rand() % 5) chasseur(p, v, rand() % 3 ? rand() % 90 : 0, 10 + 10 * (rand() % 5));
            else as_de(p, v, 10 + 10 * (rand() % 6));
        }
        for (int i = 0; i < rand() % 4; i++) {
            const V3 a = v3(1500 + (float)(rand() % 4000), (float)(rand() % 2000 - 1000), -900);
            g_murs[g_nmurs].a = a, g_murs[g_nmurs++].b = plus(a, v3(100 + (float)(rand() % 500), 100 + (float)(rand() % 500), 700 + (float)(rand() % 900)));
        }
        g_jumeaux = rand() & 1, g_vitesse = 600, g_mal = 0.01f;
        EC(g_etat_o + 0xac, float) = 1e6f;
        passer(200, kTenu);
        Mains m = kTire;
        int depuis = 0, avant = 0, duree = 0, scene_ = 0;
        g_tire = 1;
        for (int t = 0; t < 14000; t += 10) {
            if (rand() % 25 == 0) m.boutons ^= B(rand() % 16);
            if (rand() % 60 == 0) m.boutons |= B(SAR_PAD_STICK_R), m.boutons |= B(SAR_PAD_ZL);
            if (rand() % 40 == 0) m.lx = rand() % 65000 - 32500, m.ly = rand() % 65000 - 32500;
            if (rand() % 90 == 0) m.lx = m.ly = 0;
            if (rand() % 40 == 0) g_devie = rand() % 400 - 200;
            if (rand() % 20 == 0) g_devie = 0;
            if (scene_ > 0 && --scene_ == 0) { g_pause = g_milieu = 0, EC(g_etat_o + 0x38, int32_t) = 3, g_cam_o[0xec] = 0, g_lentille_o[0x60] = 1, g_autrui = 0; }
            else if (!scene_ && rand() % 250 == 0) {
                scene_ = 1 + rand() % 80;
                switch (rand() % 7) {
                case 5: jeu_regarde(1 + rand() % 90); break;
                case 6: g_milieu = rand() & 1 ? 7 : 4; break;
                case 0: g_pause = 1; break;
                case 1: EC(g_etat_o + 0x38, int32_t) = 4 + rand() % 3; break;
                case 2: g_cam_o[0xec] = 1; break;
                case 3: g_lentille_o[0x60] = 0; break;
                default: g_autrui = rand() % 6 == 0; break;
                }
            }
            if (rand() % 70 == 0) { Bete *b = &g_betes[rand() % g_nbetes]; if (vivante(b)) { if (rand() % 3) abattre(b, rand() & 1 ? 1 : 105); else b->mort = 1, detruire(b->o); } }
            const float bouclier = EC(g_etat_o + 0xac, float);
            const V3 ici = g_pose[g_ent_vaisseau].p;
            const int film0 = phase();
            passer(10, m);
            const int p = phase();
            if (film0 && p && film0 != FILM_RETOUR) {
                VOIR(norme(moins(g_pose[g_ent_vaisseau].p, ici)) < 0.01f, "monde %d : le vaisseau bouge pendant un film", monde);
                if (EC(g_etat_o + 0xac, float) != bouclier) blesse++;
            }
            films += p && !avant, duree = p ? duree + 10 : 0, longs += duree > 9500;
            depuis = p || scene_ || g_pause || g_regard || EC(g_etat_o + 0x38, int32_t) != 3 || g_facteur < 100 ? 0 : depuis + 10, avant = p;
            if (depuis == 7000) VOIR(!film_a_rendre() && !(g_etat_o[0xd5] & 1) && !(g_etat_o[0xdf] & 1) && g_jauges && g_etat_o[0xd8] & 1, "monde %d, %d ms : pas rendu : %d %d %d %d", monde, t, g_etat_o[0xd5], g_etat_o[0xdf], g_jauges, g_etat_o[0xd8]);
            VOIR(vitesse() >= 0.0999f && vitesse() <= 1, "vitesse %f", vitesse());
        }
        g_pause = 0, EC(g_etat_o + 0x38, int32_t) = 3, g_cam_o[0xec] = 0, g_lentille_o[0x60] = 1, g_autrui = 0, g_tire = 0;
        for (int i = 0; i < g_nbetes; i++) if (vivante(&g_betes[i])) g_betes[i].mort = 1, detruire(g_betes[i].o);
        atomic_store(&g_autre_ms, 0);
        passer(12000, kRien);
        RENDU();
        VOIR(!phase(), "monde %d : fini", monde);
    }
    VOIR(films > mondes / 2 && !blesse && !longs, "au hasard : %d films, %d fois blessé, %d trop longs", films, blesse, longs);
}

int main(int n, char **v) {
    g_dossier = n > 1 && *v[1] ? v[1] : NULL;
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
    g_ctx = adr(g_vm), g_autre_appel = appel_film;
    const char *message = NULL;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure && g_ralenti_sur && !g_film_sur, "sans les noms du jeu : %d", g_film_sur);
    strcpy((char *)g_mem + NOM_JAUGES, "hud_root_controller.vscript"), strcpy((char *)g_mem + CACHER_JAUGES, "handle_signal_hide_full_hud"), strcpy((char *)g_mem + NOM_FLOU, "arwing_custom_radial_blur.vscript");
    strcpy((char *)g_mem + kPanneaux[0], "HUD_Top_Left_Panel"), strcpy((char *)g_mem + kPanneaux[6], "HUD_Bottom_Left_Panel");
    strcpy((char *)g_mem + kPanneaux[8], "HUD_Bottom_Right_Panel"), strcpy((char *)g_mem + MONTRER, "show_panel");

    g_nrempl = g_nimage = 0;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_film_sur && g_film_tir_sur && g_film_flou_sur, "chargé : %d %d %d", g_film_sur, g_film_tir_sur, g_film_flou_sur);
    const int partie = n > 2 ? atoi(v[2]) : 0;   // 0 : tout ; de 1 à 4 : un quart, pour les lancer ensemble
    srand(20 + (unsigned)partie);
    if (!partie || partie == 1) essai_versions(), essai_sans(), essai_suivre_tir(), essai_epave(), essai_dedans(), essai_ecrans(), essai_details(), essai_survit(), essai_en_route(), essai_bout_de_portee(), essai_un_flou(), essai_maillages();
    if (!partie || partie == 2) essai_boutons(), essai_brefs(), essai_souris_film(), essai_interrompu(), essai_murs(), essai_bruit_film(20);
    if (!partie || partie == 3) essai_choix(), essai_croise(), essai_au_sol(), essai_bruit_film(20);
    if (!partie || partie == 4) essai_bruit_film(40);
    printf("film : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
