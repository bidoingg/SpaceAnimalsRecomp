// essai_cockpit.c : la vue intérieure, contre le faux jeu d'essai_jeu.c : ce que les instruments lisent, quand ils se montrent, où
// est le cockpit, et ce qui est changé à ses modèles, puis rendu. (Les instruments eux-mêmes : essai_tableau.c.)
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
static float tirage(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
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

// Ce que le jeu a de plus autour du cockpit : la caméra du joueur, celle du cockpit, les deux modèles et le script qui choisit
static uint8_t *g_cam_o, *g_lentille_o, *g_corps_o, *g_verriere_o, *g_choix_o, *g_options_o, *g_mission_o, *g_radio_o, *g_equipe_o, *g_double_o;
static int g_ent_modele, g_ent_lentille;
static Q4 g_q_vaisseau, g_q_camera;     // ce que le vaisseau et la caméra vont prendre à la prochaine étape
static V3 g_ecart_modele;                // en tonneau, le modèle n'est plus autour de l'œil
static int g_lentille_ns;               // l'original de la caméra est passé, combien de fois
static uint8_t *simple(uint32_t nom, const char *texte) { return composant(g_ent_vaisseau, type_de(nom, texte, 0, NULL)); }
static void poser_v(uint8_t *ou, V3 v) { memcpy(ou, &v, 12); }
static void dedans(void) {
    remettre();
    g_cockpit.ns = 0;
    regler(R_COCKPIT, 1), regler(R_VISEUR, 1), regler(R_VERROU, 1);
    EC(g_etat_o + 0x7c, int32_t) = 1;
    EC(g_etat_o + 0xa8, float) = 255, EC(g_etat_o + 0xac, float) = 191.25f;
    EC(g_etat_o + 0x5c, int32_t) = 3, EC(g_etat_o + 0x64, int32_t) = 1, EC(g_etat_o + 0x68, int32_t) = 5, EC(g_etat_o + 0x6c, int32_t) = 47;
    EC(g_etat_o + 0x98, float) = 90, EC(g_etat_o + 0x1f0, float) = 60, EC(g_etat_o + 0x1f4, float) = 60;
    g_vitesse = 0, g_copie.cam = 0, g_ecart_modele = v3(0, 0, 0);
    g_q_vaisseau = g_q_camera = (Q4){0, 0, 0, 1};
    // la caméra
    g_ent_modele = nouvelle_entite(v3(0, 0, 0)), g_ent_lentille = nouvelle_entite(v3(0, 0, 0));
    g_cam_o = simple(TYPE_CAMERA, "arwing_player_camera"), g_lentille_o = composant(g_ent_lentille, type_de(0x10ca1, "local_projection_camera", 0, NULL));
    refer(g_vaisseau_o + 0x130, g_cam_o), refer((uint8_t *)(uintptr_t)EC(g_cam_o + 0x30, uint64_t) + 0x48, g_lentille_o);
    g_cam_o[0xe9] = 1;
    EC(g_lentille_o + 0x4c, float) = 25, EC(g_lentille_o + 0x50, float) = 5000;
    EC(g_lentille_o + 0x44, float) = 45, g_lentille_o[0x60] = g_lentille_o[0x70] = 1, poser_v(g_lentille_o + 0x74, v3(-45.5f, 0, 10));
    // les modèles
    g_corps_o = composant(g_ent_modele, type_de(0xa4714d, "arwing_model", 0, NULL)), g_verriere_o = composant(g_ent_modele, type_de(0xc0c4b17, "arwing_relative_cockpit", 0, NULL));
    refer(g_vaisseau_o + 0x298, g_corps_o), EC(g_corps_o + 0x48, int32_t) = -1;
    poser_v(g_verriere_o + 0xd8, v3(1, 0, 0)), g_verriere_o[0x54] = 1;
    g_choix_o = simple(0xc401, "arwing_reflect_cockpit");
    uint8_t *modeles[2] = {g_corps_o, g_verriere_o};
    liste_de(g_choix_o, 0x50, 1, 2, 0x12, modeles);
    // les options, la mission, les messages, l'équipe, les panneaux
    g_options_o = simple(2, "settings"), g_mission_o = simple(3, "mission"), g_radio_o = simple(0xfcf971ba, "comms");
    g_options_o[0x5b] = 1, refer(g_reticule_o + 0x80, g_options_o), refer(g_vaisseau_o + 0x160, g_mission_o);
    uint8_t *aide = simple(4, "helper");
    g_equipe_o = simple(5, "wingmen");
    refer(g_vaisseau_o + 0x58, aide), refer(aide + 0x120, g_equipe_o);
    for (int k = 0; k < 3; k++) {
        uint8_t *lui = simple(6, "wingman");
        EC(g_equipe_o + 0x38 + 4 * k, int32_t) = 255 - 100 * k, EC(lui + 0x3c, int32_t) = 2, EC(lui + 0x40, int32_t) = k + 1;
        refer(g_equipe_o + 0x98 + 0x18 * k, lui);
    }
    static const struct { int quel; const char *nom; } pan[] = {{4, "HUD_Middle_Panel"}, {0, "HUD_Top_Left_Panel"}, {6, "HUD_Bottom_Left_Panel"}, {8, "HUD_Bottom_Right_Panel"}, {9, "HUD_Bottom_Right_Panel"}};
    for (int k = 0; k < 5; k++) {
        uint8_t *p = simple(0x1efc502d, "hud_panel_controller");
        EC(p + 0x5c, int32_t) = pan[k].quel, strcpy((char *)p + 0x60, pan[k].nom);
        if (pan[k].quel == 9) g_double_o = p;
    }
    memset(g_panneau, -1, sizeof g_panneau), g_demandes = 0, g_nlumieres = 0;
}
// Ce que le jeu fait en plus à chaque étape, dans l'ordre : le vaisseau vole et sa caméra se place, le modèle à montrer est choisi,
// les modèles passent, la caméra du cockpit se dessine
static void original_vol_cockpit(SarCpu *c) {
    original_vol(c);
    if (g_pause) return;
    g_pose[g_ent_modele].q = g_q_vaisseau, g_pose[g_ent_lentille].q = g_q_camera;
    g_pose[g_ent_lentille].p = plus(g_pose[g_ent_vaisseau].p, q_tourner(g_q_vaisseau, v3(-45.5f, 0, 10)));
    poser_v(g_lentille_o + 0x74, q_tourner(g_q_vaisseau, v3(-45.5f, 0, 10)));
    g_copie.cam = adr(g_cam_o), g_copie.q = g_q_camera, g_copie.o = g_pose[g_ent_vaisseau].p;
    g_pose[g_ent_modele].p = plus(g_pose[g_ent_vaisseau].p, q_tourner(g_q_vaisseau, v3(-49.638206f, 0, -7.5805998f)));
    g_pose[g_ent_modele].p = plus(g_pose[g_ent_modele].p, g_ecart_modele);
    g_cam_o[0xe9] = EC(g_etat_o + 0x7c, int32_t) == 1;   // pour la prochaine
}
static void original_choix(SarCpu *c) {
    (void)c;
    if (g_pause) return;
    const int e = EC(g_etat_o + 0x38, int32_t), vu = EC(g_etat_o + 0x7c, int32_t) == 1 && e != 4 && e != 6 && e != 10 && e != 12 && !(g_etat_o[0xdf] & 1);
    VOIR(!(g_corps_o[0x54] && g_verriere_o[0x54]), "le jeu retrouve les deux modèles visibles");
    g_verriere_o[0x54] = (uint8_t)vu, g_corps_o[0x54] = (uint8_t)!vu;
}
static void voler_cockpit(void) { appeler(F_VOL_ARWING, g_vaisseau_o, 0, original_vol_cockpit), valider(); }
static float g_plans[2];   // les plans proche et lointain avec lesquels la caméra se dessine ; 0 : ceux du niveau
static void original_lentille(SarCpu *c) {
    (void)c;
    g_lentille_ns++;
    for (int k = 0; k < 2; k++) g_plans[k] = g_lentille_o[0x62] & 1 ? EC(g_lentille_o + 0x4c + 4 * k, float) : 0;
}
static int plans_rendus(void) { return EC(g_lentille_o + 0x4c, float) == 25 && EC(g_lentille_o + 0x50, float) == 5000 && !g_lentille_o[0x62]; }
static void etapes_cockpit(int n, Mains m) {
    for (int k = 0; k < n; k++) {
        SarPad p = {.size = sizeof p, .buttons = m.boutons, .rx = m.rx, .ry = m.ry};
        g_filtre(&p, NULL);
        g_physique_prete = 0, EC(g_appli + 0x9f0, uint64_t) = 0;
        voler_cockpit();
        appeler(F_RETICULE, g_reticule_o, 0, NULL);
        appeler(F_MODELES, g_choix_o, 0, original_choix);
        appeler(F_LAMPES, g_verriere_o, 0, NULL), appeler(F_CORPS, g_corps_o, 0, NULL);
        appeler(F_CAMERA, g_lentille_o, 0, original_lentille);
        g_ns += 16666667;
    }
}

static void essai_valeurs(void) {
    dedans();
    regler(R_COCKPIT, 0), regler(R_VISEUR, 0);
    passer(200, kRien);
    VOIR(!neufs() && g_montre_ms == 0 && !g_demandes, "options éteintes : rien");
    regler(R_COCKPIT, 1);
    EC(g_etat_o + 0x7c, int32_t) = 0;
    passer(200, kRien);
    VOIR(!neufs() && !g_demandes, "vu de l'extérieur : rien");
    EC(g_etat_o + 0x7c, int32_t) = 1;
    passer(100, kRien);
    Instruments i = instruments();
    VOIR(neufs() && fabsf(i.bouclier - 0.75f) < 0.001f && fabsf(i.points - 191.25f) < 0.01f && i.bombes == 3 && i.laser == 1 && i.anneaux == 2 && i.abattus == 47, "les valeurs du vaisseau : %f %d %d %d %d", i.bouclier, i.bombes, i.laser, i.anneaux, i.abattus);
    VOIR(i.touche == 0 && !i.verrou && i.nfils == 0 && i.energie == 1 && !i.renfort && !i.aile[0] && !i.aile[1], "au repos");
    ecran(), g_ns += 100000000, passer(20, kRien);   // ils s'allument en un quart de seconde
    ecran();
    VOIR(g_formes > 55, "les écrans sont dessinés : %d formes", g_formes);
    EC(g_etat_o + 0xac, float) = 100;
    passer(60, kRien);
    i = instruments();
    VOIR(i.touche > 0.7f && fabsf(i.bouclier - 100 / 255.0f) < 0.001f, "un choc se voit : %f", i.touche);
    passer(700, kRien);
    VOIR(instruments().touche == 0, "puis s'oublie");
    // trois anneaux d'or : 383 au plus ; le jeu donne alors le plein à +0xb0
    EC(g_etat_o + 0xa8, float) = 383, EC(g_etat_o + 0xac, float) = 383;
    passer(60, kRien);
    i = instruments();
    VOIR(i.renfort && i.bouclier == 1 && i.points == 383 && i.touche == 0, "renforcé : %d %f", i.renfort, i.points);
    EC(g_etat_o + 0xa8, float) = 255, EC(g_etat_o + 0xb0, float) = 128, EC(g_etat_o + 0xac, float) = 64;
    passer(60, kRien);
    VOIR(fabsf(instruments().bouclier - 0.5f) < 0.001f, "le plein d'une difficulté : %f", instruments().bouclier);
    // la propulsion : relâchée, elle refuse jusqu'à être pleine ; vidée, elle est en surchauffe
    g_etat_o[0xd0] = 1, EC(g_etat_o + 0xa0, float) = 45;
    passer(60, kRien);
    i = instruments();
    VOIR(i.pousse && !i.froid && !i.surchauffe && fabsf(i.energie - 0.5f) < 0.001f, "elle pousse : %f", i.energie);
    g_etat_o[0xd0] = 0, g_etat_o[0xd3] = 1;
    passer(60, kRien);
    i = instruments();
    VOIR(i.froid && !i.surchauffe, "relâchée");
    EC(g_etat_o + 0xa0, float) = 90;
    passer(60, kRien);
    VOIR(instruments().surchauffe, "vidée");
    EC(g_etat_o + 0xa0, float) = 20;
    passer(60, kRien);
    VOIR(instruments().surchauffe, "elle se remplit");
    g_etat_o[0xd3] = 0, EC(g_etat_o + 0xa0, float) = 0;
    passer(60, kRien);
    VOIR(!instruments().surchauffe && instruments().energie == 1, "pleine");
    // les ailes
    EC(g_etat_o + 0x1f4, float) = 30, EC(g_etat_o + 0x1f0, float) = 0;
    passer(60, kRien);
    VOIR(instruments().aile[0] == 1 && instruments().aile[1] == 2, "gauche abîmée, droite perdue");
    g_mission_o[0xef] = 1, EC(g_etat_o + 0x1f4, float) = 10, EC(g_etat_o + 0x1f0, float) = 5;
    g_cockpit.ns = 0;
    passer(60, kRien);
    VOIR(instruments().aile[0] == 0 && instruments().aile[1] == 1, "en expert, 10 est une aile entière");
    // les équipiers
    i = instruments();
    VOIR(i.equipier[0].la && i.equipier[0].vie == 1 && fabsf(i.equipier[1].vie - 155 / 255.0f) < 0.001f && i.equipier[2].la, "l'équipe");
    EC(g_equipe_o + 0x3c, int32_t) = -1, EC(EC(EC(g_equipe_o + 0x98, uint64_t), uint64_t) + 0x40, int32_t) = 199;
    passer(200, kRien);
    i = instruments();
    VOIR(i.equipier[0].la == 0 && i.equipier[0].vie == 1 && i.equipier[1].la < 0 && i.equipier[2].la == 1, "Falco ailleurs, Slippy abattu");
    // un message de l'équipe : l'écran du milieu s'efface
    VOIR(!i.radio, "pas de message");
    g_radio_o[0x173] = 1;
    passer(200, kRien);
    VOIR(instruments().radio, "un message");
    g_radio_o[0x173] = 0;
    passer(250, kRien);
    VOIR(instruments().radio, "sa fenêtre se referme");
    passer(500, kRien);
    VOIR(!instruments().radio, "plus de message");
    g_radio_o[0x173] = 1;
    passer(100, kRien);
    EC(fiche(g_radio_o) + 0x44, int32_t) = 5;   // sa fenêtre n'est plus là : c'est ainsi que le jeu finit un message
    EC(fiche(g_radio_o) + 0x40, int32_t) += 77;
    passer(250, kRien);
    VOIR(instruments().radio, "elle se referme");
    passer(500, kRien);
    VOIR(!instruments().radio, "plus de fenêtre, plus de message");
    g_radio_o = simple(0xfcf971ba, "comms"), g_radio_o[0x173] = 1;
    passer(260, kRien);
    VOIR(instruments().radio, "une nouvelle fenêtre");
    g_radio_o[0x173] = 0;
    g_pause = 1;
    passer(500, kRien);
    ecran();
    VOIR(g_formes == 0, "en pause : rien (%d formes)", g_formes);
    g_pause = 0;
}

static uint8_t *loup(V3 p) {   // un as de Star Wolf
    static const uint32_t peres[] = {0x870ae048, 0x8bea816f};
    uint8_t *o = composant(nouvelle_entite(p), type_de(0xc88328b9, "enemy_star_wolf", 2, peres));
    EC(o + 0x3c, int32_t) = 2, o[0xf4] = 1, EC(o + 0x344, int32_t) = 5, EC(o + 0x348, int32_t) = 100;
    EC(o + 0x84, float) = -p.x, EC(o + 0x88, float) = -p.y, EC(o + 0x8c, float) = p.z, EC(o + 0xac, float) = 1, EC(o + 0xa0, float) = 1;
    return o;
}
// Ce qui se perdait d'une étape ou d'une cible à l'autre
static void essai_memoire(void) {
    // la surchauffe, vue du dehors un moment
    dedans();
    g_etat_o[0xd3] = 1, EC(g_etat_o + 0xa0, float) = 90;
    passer(60, kRien);
    VOIR(instruments().surchauffe, "vidée");
    EC(g_etat_o + 0x7c, int32_t) = 0;
    passer(700, kRien);
    EC(g_etat_o + 0x7c, int32_t) = 1, EC(g_etat_o + 0xa0, float) = 60;
    passer(60, kRien);
    VOIR(neufs() && instruments().surchauffe, "de retour : toujours en surchauffe");
    g_etat_o[0xd3] = 0, EC(g_etat_o + 0xa0, float) = 0, EC(g_etat_o + 0x7c, int32_t) = 0;
    passer(500, kRien);
    g_etat_o[0xd3] = 1, EC(g_etat_o + 0xa0, float) = 90;
    passer(100, kRien);
    EC(g_etat_o + 0xa0, float) = 50, EC(g_etat_o + 0x7c, int32_t) = 1;
    passer(100, kRien);
    VOIR(neufs() && instruments().surchauffe && instruments().energie > 0.3f, "vidée pendant qu'il était vu du dehors");
    // le plein de vie d'un ennemi touché, puis lâché, puis repris
    dedans();
    regler(R_SUIVI, 0);
    uint8_t *o = loup(v3(3000, 0, 0));
    passer(200, kTenu);
    const float plein = instruments().vie;
    EC(o + 0x348, int32_t) = 40;
    passer(100, kTenu);
    VOIR(plein == 1 && fabsf(instruments().vie - 0.4f) < 0.01f, "touché : %f, %f", plein, instruments().vie);
    passer(300, kRien);
    VOIR(!instruments().verrou && instruments().vie < 0, "lâché");
    passer(300, kTenu);
    VOIR(instruments().verrou && fabsf(instruments().vie - 0.4f) < 0.01f, "repris : toujours touché, %f", instruments().vie);
    Vise lue;
    LIRE(lue, g_vise);
    VOIR(lue.vie == instruments().vie, "le marqueur dit la même chose : %f", lue.vie);
    // l'axe du réticule, sans cible : le radar tourne avec le vaisseau
    dedans();
    motif(v3(3000, 0, 0), 1, 1);
    passer(200, kTenu);
    passer(100, kRien);
    EC(g_vaisseau_o + 0x1b0, float) = 90, placer_reticule();   // le nez à gauche : +y
    passer(200, kRien);
    Vise s;
    LIRE(s, g_vise);
    const Instruments i = instruments();
    const V3 d = ligne_du_vaisseau();
    VOIR(norme(moins(s.axe, d)) < 0.05f && d.y > 0.7f, "l'axe : (%f, %f, %f)", s.axe.x, s.axe.y, s.axe.z);
    VOIR(i.nechos == 1 && i.echo[0].x > 0.2f, "l'ennemi est passé à droite : %d, %f", i.nechos, i.nechos ? i.echo[0].x : 0);
    dedans();
    o = loup(v3(3000, 0, 0));
    passer(200, kRien);
    VOIR(instruments().nechos == 1 && instruments().echo[0].genre == E_ENNEMI, "Star Wolf est là : %d", instruments().nechos);
    o[0x51d] = 1;
    passer(200, kRien);
    VOIR(instruments().nechos == 0, "Star Wolf attend hors scène");
}

// Quand voit-on par la verrière ? Et les panneaux du jeu, cachés alors, rendus ensuite
static void essai_regle(void) {
    dedans();
    passer(100, kRien);
    VOIR(neufs() && g_panneau[6] == 0 && g_panneau[8] == 0 && g_panneau[0] == -1, "les ailes et la carte du jeu s'effacent : %d %d %d", g_panneau[0], g_panneau[6], g_panneau[8]);
    passer(1000, kRien);
    const int n = g_demandes;
    passer(2100, kRien);
    VOIR(g_panneau[9] == 0 && g_double_o[0x55], "le deuxième panneau du même nom aussi");
    VOIR(g_demandes - n >= 6 && g_demandes - n <= 12, "redit deux fois par seconde : %d", g_demandes - n);
    regler(R_EPURE, 1);
    passer(60, kRien);
    VOIR(g_panneau[0] == 0, "les jauges aussi");
    regler(R_EPURE, 0);
    passer(60, kRien);
    VOIR(g_panneau[0] == 1 && g_panneau[6] == 0, "et reviennent");
    g_pause = 1;
    passer(900, kRien);
    VOIR(g_panneau[6] == 0 && g_panneau[8] == 0, "une pause ne les rend pas");
    g_pause = 0;
    passer(100, kRien);
    // Les panneaux reviennent, sauf là où c'est le jeu qui les cache : une caméra forcée, ses jauges cachées, une cinématique
    struct { uint8_t *ou; uint8_t v, avant; const char *quoi; } cas[] = {{g_etat_o + 0x7c, 0, 1, "la vue de l'extérieur"}, {g_etat_o + 0xdf, 1, 0, "une caméra forcée"}, {g_cam_o + 0xec, 1, 0, "une caméra dirigée"},
                                                                       {g_vaisseau_o + 0x218, 1, 0, "les jauges cachées"}, {g_etat_o + 0x38, 7, 3, "une cinématique"}};
    for (int k = 0; k < 5; k++) {
        *cas[k].ou = cas[k].v;
        passer(500, kRien);
        const int rendus = k == 0 || k == 2;
        VOIR(!neufs() && g_panneau[6] == rendus && g_panneau[8] == rendus && !atomic_load(&g_vifs), "%s : dehors (%d %d)", cas[k].quoi, g_panneau[6], g_panneau[8]);
        *cas[k].ou = cas[k].avant;
        passer(100, kRien);
        VOIR(neufs() && g_panneau[6] == 0, "%s finie : dedans", cas[k].quoi);
    }
    g_etat_o[0xdf] = 1;
    passer(500, kRien);
    g_etat_o[0xdf] = 0;
    passer(40, kRien);
    g_panneau[6] = g_panneau[8] = 1;   // le jeu les remontre tous en rendant sa caméra
    passer(120, kRien);
    VOIR(g_panneau[6] == 0 && g_panneau[8] == 0, "recachés aussitôt");
    // (essais) le réglage qui laisse ceux du jeu, mis en vol puis retiré
    g_sans = SANS_PANNEAUX;
    passer(60, kRien);
    VOIR(neufs() && g_panneau[6] == 1 && g_panneau[8] == 1, "laissés au jeu : rendus");
    g_sans = 0;
    passer(60, kRien);
    VOIR(g_panneau[6] == 0 && g_panneau[8] == 0, "puis cachés de nouveau");
    g_etat_o[0x209] = 1;
    passer(500, kRien);
    VOIR(neufs(), "un demi-tour, la caméra tourne : toujours dedans");
    g_options_o[0x5b] = 0;
    passer(500, kRien);
    VOIR(!neufs(), "un demi-tour, l'option coupée : dehors");
    g_etat_o[0x209] = 0;
    passer(100, kRien);
    VOIR(neufs(), "fini : dedans");
    regler(R_COCKPIT, 0);
    passer(100, kRien);
    VOIR(neufs() && g_panneau[6] == 1 && g_panneau[8] == 1, "le viseur seul ne cache rien");
    // coupé pendant une caméra que le niveau dirige : les panneaux reviennent quand même
    regler(R_COCKPIT, 1);
    passer(100, kRien);
    g_etat_o[0xdf] = 1;
    passer(500, kRien);
    VOIR(g_panneau[6] == 0, "une caméra forcée : cachés");
    regler(R_COCKPIT, 0);
    passer(100, kRien);
    VOIR(g_panneau[6] == 1 && g_panneau[8] == 1 && g_panneau[9] == 1, "coupé : rendus");
    g_etat_o[0xdf] = 0;
    regler(R_COCKPIT, 1);
    passer(100, kRien);
    EC(g_etat_o + 0x38, int32_t) = 10;   // il ne vole plus vraiment, et on le voit du dehors
    passer(200, kRien);
    VOIR(g_panneau[6] == 1 && g_panneau[8] == 1, "un autre état : rendus");
    EC(g_etat_o + 0x38, int32_t) = 3;
    regler(R_COCKPIT, 0);
    passer(100, kRien);
    // un autre véhicule n'a pas de cockpit
    EC(EC(g_etat_o, uint64_t) + 0x30, uint32_t) = 0x1234;
    passer(500, kRien);
    VOIR(!neufs(), "pas un Arwing : rien");
}

static Q4 q_autour(V3 a, float degres) {
    const float s = sinf(degres / DEG / 2);
    return (Q4){a.x * s, a.y * s, a.z * s, cosf(degres / DEG / 2)};
}
static float q_ecart(Q4 a, Q4 b) { return 2 * DEG * acosf(borne(fabsf(q_scalaire(a, b)), 0, 1)); }

static void essai_place(void) {
    dedans();
    etapes_cockpit(5, kRien);
    VOIR(g_poses[ICI].dedans && q_ecart(g_poses[ICI].q, (Q4){0, 0, 0, 1}) < 0.05f && g_poses[ICI].champ == 45, "tout droit");
    // le vaisseau tourne, sa caméra derrière lui : la rotation de l'un à l'autre
    srand(5);
    for (int k = 0; k < 400; k++) {
        const V3 a = unitaire(v3(tirage(-1, 1), tirage(-1, 1), tirage(-1, 1)));
        g_q_vaisseau = q_autour(a, tirage(-180, 180));
        const Q4 r = q_autour(unitaire(v3(tirage(-1, 1), tirage(-1, 1), tirage(-1, 1))), tirage(-12, 12));
        g_q_camera = q_fois(g_q_vaisseau, q_inverse(r));
        etapes_cockpit(1, kRien);
        VOIR(g_poses[ICI].dedans && q_ecart(g_poses[ICI].q, r) < 0.1f && q_scalaire(g_poses[ICI].q, g_poses[ICI - 1].q) >= -1e-4f, "place %d : à %f degrés", k, q_ecart(g_poses[ICI].q, r));
        VOIR(!g_navire.camera, "vue une fois");
        // un point du cockpit passe au même endroit par le chemin du jeu : monde, puis caméra
        const SarHudCanvas c = {.width = 3440, .height = 1440};
        Vue v = kVueDuJeu;
        float s[2];
        v.q = g_poses[ICI].q;
        const V3 m = kEcrans[0][1].coin[0], monde_ = q_tourner(g_q_vaisseau, plus(m, v3(1 - 49.638206f, 0, -7.5805998f))), l = q_tourner(q_inverse(g_q_camera), moins(monde_, q_tourner(g_q_vaisseau, v3(-45.5f, 0, 10))));
        if (!vers_image(&c, &v, m, s)) continue;
        const float x = 1720 + l.y / -l.x * 720 / tanf(22.5f / DEG), y = 720 - l.z / -l.x * 720 / tanf(22.5f / DEG);
        VOIR(fabsf(x - s[0]) < 1.5f && fabsf(y - s[1]) < 1.5f, "(%f, %f) au lieu de (%f, %f)", s[0], s[1], x, y);
    }
    // avant que la caméra se dessine, ce que le script vient d'écrire suffit : pas ce que l'étape d'avant en a laissé
    g_vitesse = 9000, g_q_vaisseau = q_autour(v3(0, 0, 1), 40), g_q_camera = q_autour(v3(0, 0, 1), 37);
    voler_cockpit();
    VOIR(q_ecart(g_poses[ICI].q, q_autour(v3(0, 0, 1), 3)) < 0.05f && g_navire.camera, "la place d'après le script : %f degrés", q_ecart(g_poses[ICI].q, (Q4){0, 0, 0, 1}));
    VOIR(g_tonneau.ns == g_ns && norme(g_tonneau.e) < 0.02f, "l'œil est là où est le vaisseau : à %f", norme(g_tonneau.e));
    g_ecart_modele = v3(0, 1, -2), g_ns += 16666667;
    voler_cockpit();
    VOIR(fabsf(norme(g_tonneau.e) - sqrtf(5)) < 0.02f, "et l'écart d'un tonneau : %f", norme(g_tonneau.e));
    g_vitesse = 0, g_ecart_modele = v3(0, 0, 0), g_ns += 16666667;
    // une secousse penche la caméra après le script : sa place exacte l'emporte
    g_q_vaisseau = g_q_camera = (Q4){0, 0, 0, 1};
    etapes_cockpit(2, kRien);
    const Q4 secousse = q_autour(v3(1, 0, 0), 2);
    voler_cockpit();
    g_pose[g_ent_lentille].q = secousse, g_pose[g_ent_lentille].p = plus(g_pose[g_ent_lentille].p, v3(0, 0.5f, -1));
    appeler(F_CAMERA, g_lentille_o, 0, original_lentille);
    VOIR(q_ecart(g_poses[ICI].q, q_inverse(secousse)) < 0.05f, "une secousse se voit : %f", q_ecart(g_poses[ICI].q, (Q4){0, 0, 0, 1}));
    VOIR(norme(moins(g_poses[ICI].o, v3(0, 0.5f, -1))) < 1e-3f, "et déplace l'œil : (%f, %f, %f)", g_poses[ICI].o.x, g_poses[ICI].o.y, g_poses[ICI].o.z);
    g_ns += 16666667;
    // une autre caméra, ou un œil qui n'est pas à sa place : rien n'est pris
    uint8_t *autre = composant(nouvelle_entite(v3(0, 0, 0)), type_de(0x10ca1, "local_projection_camera", 0, NULL));
    autre[0x60] = autre[0x70] = 1, EC(autre + 0x44, float) = 30, poser_v(autre + 0x74, v3(-45.5f, 0, 10));
    voler_cockpit();
    appeler(F_CAMERA, autre, 0, original_lentille);
    VOIR(g_poses[ICI].champ == 45 && g_navire.camera, "une autre caméra");
    poser_v(g_lentille_o + 0x74, v3(-300, 0, 50)), EC(g_lentille_o + 0x44, float) = 60;
    appeler(F_CAMERA, g_lentille_o, 0, original_lentille);
    VOIR(g_poses[ICI].champ == 45, "un œil ailleurs");
    EC(g_lentille_o + 0x44, float) = 45;
    // en pause, le script passe mais rien ne bouge
    const uint64_t ns = g_poses[ICI].ns;
    g_pause = 1;
    etapes_cockpit(3, kRien);
    VOIR(g_poses[ICI].ns == ns, "en pause, la place reste");
    g_pause = 0;
    // la caméra entre et sort une étape après le réglage
    dedans();
    etapes_cockpit(4, kRien);
    EC(g_etat_o + 0x7c, int32_t) = 0;
    etapes_cockpit(1, kRien);
    VOIR(!g_poses[ICI].dedans && g_poses[ICI - 1].dedans, "sorti");
    EC(g_etat_o + 0x7c, int32_t) = 1;
    etapes_cockpit(1, kRien);
    VOIR(!g_poses[ICI].dedans, "la caméra n'est pas encore à l'œil");
    etapes_cockpit(1, kRien);
    VOIR(g_poses[ICI].dedans, "elle y est");
}

static void essai_entre_deux(void) {   // ce qui est montré entre les étapes
    const uint64_t pas = 16666667, t = 1000 * pas;
    const Q4 un = {0, 0, 0, 1}, a = q_autour(v3(1, 0, 0), 2), b = q_autour(v3(1, 0, 0), 6);
    const Pose_vue p[POSES] = {[ICI - 2] = {t - 2 * pas, un, 45, 1}, [ICI - 1] = {t - pas, a, 45, 1}, [ICI] = {t, b, 45, 1}};
    Q4 q = un;
    V3 o;
    float champ = 0, avant = -1;
    for (int k = 0; k <= 60; k++) {   // de la dernière étape à deux pas plus tard : de l'avant-avant-dernière à la dernière, sans à-coup
        const uint64_t ns = t + (uint64_t)k * pas / 30 - pas + (uint64_t)g_retard_image;
        VOIR(pose_lire(p, ns, &q, &champ, &o) && champ == 45, "montrée");
        const float d = q_ecart(q, un);
        VOIR(d >= avant - 0.02f && d - avant < 1.2f + (avant < 0 ? 2 : 0), "de %f à %f degrés", avant, d);
        if (k == 30) VOIR(fabsf(d - 2) < 0.05f, "au milieu, l'avant-dernière : %f", d);
        avant = d;
    }
    VOIR(fabsf(avant - 6) < 0.05f, "à la fin, la dernière : %f", avant);
    Pose_vue s[POSES];
    memcpy(s, p, sizeof s), s[ICI].o = v3(0, 0, 2);
    VOIR(pose_lire(s, t + (uint64_t)g_retard_image + pas / 2, &q, &champ, &o) && fabsf(o.z - 1) < 0.05f, "une secousse s'installe : %f", o.z);
    memcpy(s, p, sizeof s), s[ICI].dedans = 0;
    VOIR(!pose_lire(s, t + (uint64_t)g_retard_image + pas / 2, &q, &champ, &o), "il sort : rien");
    memcpy(s, p, sizeof s), s[ICI - 2].dedans = s[ICI - 1].dedans = 0;
    VOIR(pose_lire(s, t + (uint64_t)g_retard_image + pas / 2, &q, &champ, &o) && q_ecart(q, b) < 0.01f, "il entre : la nouvelle place, sans glisser");
    VOIR(!pose_lire(s, t + (uint64_t)g_retard_image - pas / 2, &q, &champ, &o), "pas avant");
    VOIR(!pose_lire(p, t + 400000000u, &q, &champ, &o), "vieux : rien");
    memset(s, 0, sizeof s), s[ICI] = p[ICI];
    VOIR(!pose_lire(s, t, &q, &champ, &o), "une seule étape connue : pas encore");
    memcpy(s, p, sizeof s), s[ICI - 1].ns = t - 400000000u, s[ICI - 2].ns = t - 400000000u - pas;
    VOIR(pose_lire(s, t + (uint64_t)g_retard_image, &q, &champ, &o) && q_ecart(q, a) < 0.01f, "un à-coup du jeu : l'avant-dernière");
    // quel que soit le retard de l'image, jusqu'au plus grand : la place d'une étape avant, moins ce retard
    for (int k = 0; k < POSES; k++) s[k] = (Pose_vue){t - (uint64_t)(ICI - k) * pas, q_autour(v3(1, 0, 0), 3 * (float)k), 45, 1, v3(0, 0, (float)k)};
    const int64_t avant_ = g_retard_image;
    for (int ms = 0; ms <= 60; ms += 4) {
        g_retard_image = ms * 1000000ll;
        for (int k = 0; k < 10; k++) {
            const float veut = ICI - 1 + (float)k / 10 - (float)ms * 1e6f / (float)pas;
            VOIR(pose_lire(s, t + (uint64_t)k * pas / 10, &q, &champ, &o) && fabsf(o.z - veut) < 0.01f && fabsf(q_ecart(q, un) - 3 * veut) < 0.05f, "retard de %d ms : %f au lieu de %f", ms, o.z, veut);
        }
    }
    g_retard_image = avant_;
}

static int lumiere_dite(const uint8_t *modele, const char *mot, float x, float y) {
    for (int m = 0; m < g_nlumieres; m++)
        for (int k = 0; g_lumieres[m].modele == adr(modele) && k < g_lumieres[m].n; k++)
            if (!strcmp(g_lumieres[m].dits[k], mot)) return g_lumieres[m].valeurs[k][0] == x && g_lumieres[m].valeurs[k][1] == y;
    return 0;
}
static int lumieres_n(const uint8_t *modele) {
    for (int m = 0; m < g_nlumieres; m++)
        if (g_lumieres[m].modele == adr(modele)) return g_lumieres[m].n;
    return 0;
}
static int verre_clair(void) {   // aucun des quatre voiles du verre ne reste, ni ses reflets
    static const char *const kVoiles[] = {"opacity", "glass_edge_darkening", "grime_opacity_mult", "scratch_opacity", "albedo"};
    char mot[64];
    int n = 0;
    for (int k = 0; k < 5; k++) snprintf(mot, sizeof mot, "veh_cin_arwing_door_interior %s", kVoiles[k]), n += lumiere_dite(g_corps_o, mot, 0, 0);
    return n == 5 && lumiere_dite(g_corps_o, "veh_cin_arwing_door_interior roughness_mult", 10, 0);
}
static V3 pivot_de(const uint8_t *o) { return lire_v(adr(o) + 0xd8); }
static void essai_modeles(void) {
    dedans();
    regler(R_COCKPIT, 0), regler(R_VISEUR, 0);
    etapes_cockpit(5, kRien);
    VOIR(g_verriere_o[0x54] && !g_corps_o[0x54] && pivot_de(g_verriere_o).z == 0 && !g_corps_o[0x5d] && !lumieres_n(g_verriere_o) && !lumieres_n(g_corps_o), "éteint : rien n'est touché : %d %d, (%f), %d, %d", g_verriere_o[0x54], g_corps_o[0x54], pivot_de(g_verriere_o).z, g_corps_o[0x5d], g_nlumieres);
    regler(R_COCKPIT, 1);
    etapes_cockpit(3, kRien);
    VOIR(fabsf(pivot_de(g_verriere_o).z - 0.9f) < 1e-5f && pivot_de(g_verriere_o).x == 1, "le tableau de bord monte : %f", pivot_de(g_verriere_o).z);
    VOIR(lumieres_n(g_verriere_o) == 16 && lumiere_dite(g_verriere_o, "veh_cin_arwing_screen_ctr v_range", 10, 11) && lumiere_dite(g_verriere_o, "veh_cin_arwing_screen_lf background_emissive", 0, 0), "les écrans s'éteignent : %d", lumieres_n(g_verriere_o));
    VOIR(lumieres_n(g_corps_o) == 0 && g_modele.pivot.z == 0.9f && !g_modele.corps, "le vaisseau n'est pas touché");
    regler(R_HAUSSE, 2);
    etapes_cockpit(1, kRien);
    VOIR(fabsf(pivot_de(g_verriere_o).z - 1.3f) < 1e-5f, "plus haut");
    regler(R_HAUSSE, 0);
    etapes_cockpit(1, kRien);
    VOIR(pivot_de(g_verriere_o).z == 0, "comme dans le jeu");
    // l'autre intérieur
    regler(R_HAUSSE, 1), regler(R_INTERIEUR, 1);
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && !g_verriere_o[0x54] && g_corps_o[0x5d] && fabsf(pivot_de(g_corps_o).z - 2.2f) < 0.01f && fabsf(pivot_de(g_corps_o).x - 1) < 0.01f, "l'intérieur du vaisseau : pivot (%f, %f, %f)", pivot_de(g_corps_o).x, pivot_de(g_corps_o).y, pivot_de(g_corps_o).z);
    VOIR(EC(g_corps_o + 0x48, int32_t) == 4, "le niveau des cinématiques");
    VOIR(g_plans[0] == 1 && g_plans[1] == 0 && plans_rendus(), "vu de près : de %f à %f", g_plans[0], g_plans[1]);
    g_lentille_o[0x62] = 1;
    etapes_cockpit(1, kRien);
    VOIR(g_plans[0] == 1 && g_plans[1] == 5000 && g_lentille_o[0x62] == 1 && EC(g_lentille_o + 0x4c, float) == 25, "le plan lointain qu'elle avait : %f", g_plans[1]);
    g_lentille_o[0x62] = 0;
    VOIR(g_modele.corps && fabsf(g_modele.pivot.z - 2.2f) < 1e-5f && lumieres_n(g_corps_o) == 22 && verre_clair(), "ses écrans et sa verrière : %d", lumieres_n(g_corps_o));
    g_pause = 1;
    etapes_cockpit(10, kRien);
    VOIR(g_corps_o[0x54] && !g_verriere_o[0x54] && g_corps_o[0x5d] && fabsf(pivot_de(g_corps_o).z - 2.2f) < 0.01f && g_plans[0] == 1, "en pause aussi");
    regler(R_INTERIEUR, 0);   // coupé en pause : il reste montré, avec ses matières, puis tout est rendu ensemble
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && !g_verriere_o[0x54] && lumieres_n(g_corps_o) == 22, "coupé en pause : %d", lumieres_n(g_corps_o));
    g_pause = 0;
    etapes_cockpit(2, kRien);
    VOIR(!g_corps_o[0x54] && g_verriere_o[0x54] && !lumieres_n(g_corps_o) && lumieres_n(g_verriere_o) == 16, "puis rendu : %d %d", lumieres_n(g_corps_o), lumieres_n(g_verriere_o));
    VOIR(g_plans[0] == 0 && plans_rendus(), "et la caméra aussi : %f", g_plans[0]);
    regler(R_INTERIEUR, 1);
    etapes_cockpit(3, kRien);
    // en tonneau, l'axe est sous le vaisseau : son modèle s'écarte de l'œil, le pivot le ramène
    etapes_cockpit(1, kRien);
    g_q_vaisseau = q_autour(v3(1, 0, 0), 90);
    const V3 ecart = moins(v3(0, 0, -3), q_tourner(q_autour(v3(1, 0, 0), 90), v3(0, 0, -3)));
    g_ecart_modele = ecart;
    voler_cockpit();
    appeler(F_MODELES, g_choix_o, 0, original_choix);
    const V3 rendu = plus(q_tourner(g_q_vaisseau, moins(pivot_de(g_corps_o), v3(1, 0, 2.2f))), ecart);
    VOIR(norme(rendu) < 0.01f, "en tonneau, il reste autour de l'œil : à %f", norme(rendu));
    g_q_vaisseau = (Q4){0, 0, 0, 1}, g_ecart_modele = v3(0, 0, 0);
    etapes_cockpit(2, kRien);
    // dehors : tout est rendu
    EC(g_etat_o + 0x7c, int32_t) = 0;
    etapes_cockpit(2, kRien);
    VOIR(g_corps_o[0x54] && !g_verriere_o[0x54] && !g_corps_o[0x5d] && norme(pivot_de(g_corps_o)) == 0 && norme(moins(pivot_de(g_verriere_o), v3(1, 0, 0))) == 0 && EC(g_corps_o + 0x48, int32_t) == -1, "dehors : les modèles du jeu, à leur place");
    VOIR(g_plans[0] == 0 && plans_rendus(), "et la caméra du jeu : %f", g_plans[0]);
    VOIR(!lumieres_n(g_corps_o) && !lumieres_n(g_verriere_o), "et leurs lumières : %d %d", lumieres_n(g_corps_o), lumieres_n(g_verriere_o));
    // dedans de nouveau, puis l'option coupée en vol
    EC(g_etat_o + 0x7c, int32_t) = 1;
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && !g_verriere_o[0x54], "dedans de nouveau");
    regler(R_INTERIEUR, 0);
    etapes_cockpit(2, kRien);
    VOIR(!g_corps_o[0x54] && g_verriere_o[0x54] && !g_corps_o[0x5d] && norme(pivot_de(g_corps_o)) == 0 && !lumieres_n(g_corps_o) && lumieres_n(g_verriere_o) == 16, "l'option coupée : le cockpit du jeu, écrans éteints");
    regler(R_COCKPIT, 0);
    etapes_cockpit(2, kRien);
    VOIR(pivot_de(g_verriere_o).z == 0 && !lumieres_n(g_verriere_o) && g_verriere_o[0x54], "tout coupé : comme dans le jeu");
    // l'intérieur seul : il garde ses propres écrans
    regler(R_INTERIEUR, 1);
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && lumieres_n(g_corps_o) == 6 && fabsf(pivot_de(g_corps_o).z - 1.8f) < 0.01f && g_plans[0] == 1, "l'intérieur seul : %d", lumieres_n(g_corps_o));
    // seul lui aussi, il suit l'œil en tonneau
    g_q_vaisseau = q_autour(v3(1, 0, 0), 90), g_ecart_modele = ecart;
    etapes_cockpit(1, kRien);
    const V3 seul = plus(q_tourner(g_q_vaisseau, moins(pivot_de(g_corps_o), v3(1, 0, 1.8f))), ecart);
    VOIR(norme(seul) < 0.01f, "l'intérieur seul, en tonneau : à %f", norme(seul));
    g_q_vaisseau = (Q4){0, 0, 0, 1}, g_ecart_modele = v3(0, 0, 0);
    // ses écrans s'éteignent avec les nôtres, et se rallument quand on les coupe ; de même s'ils ne se montrent pas (jauges cachées)
    regler(R_COCKPIT, 1);
    etapes_cockpit(3, kRien);
    VOIR(lumieres_n(g_corps_o) == 22, "écrans éteints : %d", lumieres_n(g_corps_o));
    regler(R_COCKPIT, 0);
    etapes_cockpit(2, kRien);
    VOIR(lumieres_n(g_corps_o) == 6, "écrans rallumés : %d", lumieres_n(g_corps_o));
    regler(R_COCKPIT, 1);
    etapes_cockpit(3, kRien);
    g_vaisseau_o[0x218] = 1;
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && lumieres_n(g_corps_o) == 6, "jauges cachées : les écrans du jeu, %d", lumieres_n(g_corps_o));
    g_vaisseau_o[0x218] = 0;
    // un état où le joueur ne vole plus, mais où le jeu montre encore son cockpit : les écrans du jeu
    EC(g_etat_o + 0x38, int32_t) = 8;
    etapes_cockpit(3, kRien);
    VOIR(g_corps_o[0x54] && lumieres_n(g_corps_o) == 6, "plus en vol : les écrans du jeu, %d", lumieres_n(g_corps_o));
    EC(g_etat_o + 0x38, int32_t) = 3;
    // une cinématique prend le vaisseau et le montre, ou le cache, elle-même : sans le script du jeu, donc sans nous
    for (int cas = 0; cas < 4; cas++) {
        etapes_cockpit(3, kRien);
        VOIR(g_corps_o[0x54] && !g_verriere_o[0x54] && g_corps_o[0x5d], "dedans");
        if (cas == 1) EC(g_etat_o + 0x38, int32_t) = 7;
        else if (!cas) EC(g_etat_o + 0x7c, int32_t) = 0;
        g_corps_o[0x54] = cas != 3, g_verriere_o[0x54] = 0;
        for (int k = 0; k < 3; k++) appeler(F_MODELES, g_choix_o, 0, NULL);   // l'original ne choisit rien
        VOIR(g_corps_o[0x54] == (cas != 3) && !g_verriere_o[0x54] && !g_corps_o[0x5d] && norme(pivot_de(g_corps_o)) == 0, "cinématique %d : le vaisseau se voit, à sa place : %d %d", cas, g_corps_o[0x54], g_verriere_o[0x54]);
        EC(g_etat_o + 0x38, int32_t) = 3, EC(g_etat_o + 0x7c, int32_t) = 1;
    }
    regler(R_COCKPIT, 0);
    etapes_cockpit(3, kRien);
    // un équipier a le même script : jamais vu de l'intérieur, jamais touché
    uint8_t *corps = composant(g_ent_vaisseau, type_de(0xa4714d, "arwing_model", 0, NULL)), *verriere = composant(g_ent_vaisseau, type_de(0xc0c4b17, "arwing_relative_cockpit", 0, NULL));
    uint8_t *choix_ = simple(0xc401, "arwing_reflect_cockpit"), *deux[2] = {corps, verriere};
    liste_de(choix_, 0x50, 1, 2, 0x12, deux), corps[0x54] = 1;
    regler(R_COCKPIT, 1);
    for (int k = 0; k < 4; k++) {
        etapes_cockpit(1, kRien);
        appeler(F_MODELES, choix_, 0, NULL), appeler(F_CORPS, corps, 0, NULL), appeler(F_LAMPES, verriere, 0, NULL);
    }
    corps[0x54] = 0, verriere[0x54] = 1;   // un second joueur, vu lui aussi de l'intérieur : pas davantage
    appeler(F_MODELES, choix_, 0, NULL);
    VOIR(!corps[0x54] && verriere[0x54] && !corps[0x5d] && g_corps_o[0x54], "le vaisseau d'un autre joueur");
    corps[0x54] = 1, verriere[0x54] = 0;
    VOIR(corps[0x54] && !verriere[0x54] && !corps[0x5d] && !lumieres_n(corps) && !lumieres_n(verriere) && g_corps_o[0x54] && g_corps_o[0x5d], "un équipier est laissé tranquille");
    // une liste incomplète
    EC(g_choix_o + 0xc00 + 0x18 + 8, int32_t) = 1;
    etapes_cockpit(2, kRien);
    VOIR(1, "un seul modèle : rien, et pas de chute");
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
    // d'après les ancêtres d'un type : équipiers, bonus, caisses, et ce qui n'a pas de corps
    static const struct { uint32_t nom, pere; int genre; } autres[] = {{0x0a51ade9, 1, E_AMI}, {0x8aa1c336, 0x0a51ade9, E_AMI}, {0xc782c997, 0x4f0f82b7, E_OBJET}, {0xc9367794, 0x4f0f82b7, E_OBJET}, {0x6e8f5101, 0x4f0f82b7, -1},
                                                                    {0xeb171fd3, 0x4f0f82b7, -1}, {0x111, 0x3d8c012a, -1}, {0x8339cfde, 1, E_OBJET}, {0xb1c6c5ae, 1, E_OBJET}, {0xd019fc82, 1, -1}};
    for (size_t k = 0; k < sizeof autres / sizeof *autres; k++) {
        dedans();
        const uint32_t peres[] = {autres[k].pere, 0x8bea816f};
        uint8_t *t = type_de(autres[k].nom, "autre", 2, peres), *e = composant(nouvelle_entite(v3(2000, 500, 0)), t);
        EC(e + 0x3c, int32_t) = 2, e[0xf4] = 1, EC(e + 0x84, float) = -2000, EC(e + 0x88, float) = -500, EC(e + 0xa0, float) = 1;
        passer(200, kRien);
        i = instruments();
        VOIR(autres[k].genre < 0 ? i.nechos == 0 : i.nechos == 1 && i.echo[0].genre == autres[k].genre, "%x : %d échos, genre %d", autres[k].nom, i.nechos, i.nechos ? i.echo[0].genre : -1);
        if (autres[k].genre == E_OBJET && autres[k].pere == 0x4f0f82b7) {
            EC(e + 0x5c, int32_t) = 1;
            passer(200, kRien);
            VOIR(instruments().nechos == 0, "ramassé");
        }
        if (autres[k].genre == E_AMI) {
            EC(e + 0x40, int32_t) = 199;
            passer(200, kRien);
            VOIR(instruments().nechos == 0, "absent");
        }
    }
    // le bord d'une zone ouverte
    dedans();
    EC(g_etat_o + 0x1cc, int32_t) = 1, poser_v(g_etat_o + 0x214, v3(1000, 0, 0)), poser_v(g_etat_o + 0x220, v3(9000, 9000, 4000));
    passer(200, kRien);
    i = instruments();
    VOIR(i.bord && i.libre && fabsf(i.coin[0][1] * 9000 - 10000) < 90 && fabsf(i.coin[0][0] * 9000 + 9000) < 90, "le bord : %f %f", i.coin[0][0] * 9000, i.coin[0][1] * 9000);
    ecran();
    dedans();
    motif(v3(3000, 0, 0), 1, 1), boss = ennemi(0x1c91c4bb, "boss", v3(8000, 2000, 0), 1), EC(boss + 0x35c, int32_t) = 100;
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
    // un vaisseau de Star Wolf n'a qu'une boîte : l'aile choisie y est ajoutée, de son côté
    dedans();
    regler(R_SUIVI, 0), regler(R_CASSE, 2);
    uint8_t *l = ennemi(TYPE_LOUP, "wolf.vscript", v3(3000, 0, 0), 0);
    static const uint32_t loup[] = {0x870ae048, 0x8ed78914, 0x8bea816f};
    EC(l, uint64_t) = adr(type_de(TYPE_LOUP, "wolf.vscript", 3, loup)), EC(l + 0x344, int32_t) = 4;
    const int e_loup = entite_n(EC(fiche(l) + 8, uint64_t));
    g_pose[e_loup].q = (Q4){0, 0, 1, 0}, boite(e_loup, 0, v3(0, 0, 0), v3(40, 40, 40));
    g_loup_sur = 1;
    passer(300, kTenu);
    i = instruments();
    VOIR(i.verrou && i.partie < 0 && i.nfils == 1 && !i.fil[0].visee, "Star Wolf en entier : %d boîte, partie %d", i.nfils, i.partie);
    for (int cote = -1; cote < 2; cote += 2) {
        for (int k = 0; k < 4 && verrou().cle.partie != ZONE + (cote > 0); k++) passer(100, (Mains){.boutons = B(SAR_PAD_ZL), .rx = cote * 30000}), passer(80, kTenu);
        passer(100, kTenu);
        i = instruments();
        float x = 0;
        for (int k = 0; k < 8; k++) x += (i.fil[1].coin[k].x - i.fil[0].coin[k].x) / 8;
        VOIR(i.partie == ZONE + (cote > 0) && i.nfils == 2 && !i.fil[0].visee && i.fil[1].visee && x * (float)cote > 0.1f, "son aile : %d boîtes, partie %d, à %f", i.nfils, i.partie, x);
        ecran();
    }
    regler(R_CASSE, 0);
    (void)o;
}

static void essai_bruit_cockpit(void) {
    static const uint32_t noms[] = {0x9d90bf26, 0x7af65d16, 0x5fdf9fb7, 0x56c12920, 0xfe17d836, 0x9c964784, 0x359e15aa, 0xceeaea46, 0x35e96fe3, 0x23925e14, 0x83314609, 0x870ae048, 0x80df952c, 0x0a51ade9, 0xd8224cd8, 0x77777777};
    srand(17);
    for (int tour = 0; tour < 120; tour++) {
        dedans();
        regler(R_VERROU, rand() % 4), regler(R_SUIVI, rand() % 101), regler(R_PARTIES, rand() & 1), regler(R_RALENTI, rand() % 3), regler(R_COCKPIT, rand() & 1), regler(R_VISEUR, rand() & 1), regler(R_HAUSSE, rand() % 3), regler(R_EPURE, rand() & 1), regler(R_INTERIEUR, rand() & 1);
        for (int k = 0x5c; k < 0x240; k += 4)
            if (k != 0x7c && k != 0xdc && k != 0xe0 && rand() % 12 == 0) EC(g_etat_o + k, uint32_t) = rand() & 1 ? (uint32_t)rand() % 60 : (uint32_t)rand() * 7919u;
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
            const Mains m = {.boutons = (uint64_t)rand() & 0xffff, .rx = rand() % 65535 - 32767};
            passer(20, m);
            g_q_vaisseau = q_autour(unitaire(v3(tirage(-1, 1), tirage(-1, 1), tirage(-1, 1))), tirage(-180, 180)), g_q_camera = rand() & 1 ? g_q_vaisseau : q_autour(v3(0, 0, 1), tirage(-90, 90));
            if (rand() % 9 == 0) g_q_camera = (Q4){NAN, 0, 0, 0};
            etapes_cockpit(1 + rand() % 3, m);
            ecran();
        }
    }
}

int main(void) {
    g_suivre = 0;   // comme il est construit pour jouer
    g_mem = mmap(NULL, MAIN_TAILLE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    g_ents = calloc(NB, 0xb8), g_comps = calloc(NB, 0x58), g_liens = calloc(NB, 16), g_moteur = calloc(1, 0x200), g_appli = calloc(1, 0x2000), g_vm = calloc(1, 0x100);
    for (int f = 0; f < F_NB; f++) memcpy(g_mem + kFonctions[f].adresse, kFonctions[f].debut, 16);
    strcpy((char *)g_mem + TYPE_ENNEMI, "enemy_base.vscript"), strcpy((char *)g_mem + VARIABLE_VITESSE, "sim.speed_factor");
    strcpy((char *)g_mem + kProprietes[P_CIBLE].nom, "DBG_target"), strcpy((char *)g_mem + kProprietes[P_STICK].nom, "move_input");
    strcpy((char *)g_mem + kProprietes[P_STICK_AJUSTE].nom, "move_input_adjusted");
    strcpy((char *)g_mem + kPanneaux[0], "HUD_Top_Left_Panel"), strcpy((char *)g_mem + kPanneaux[6], "HUD_Bottom_Left_Panel");
    strcpy((char *)g_mem + kPanneaux[8], "HUD_Bottom_Right_Panel"), strcpy((char *)g_mem + MONTRER, "show_panel");
    strcpy((char *)g_mem + kProprietes[P_VISIBLE].nom, "visible"), strcpy((char *)g_mem + kProprietes[P_PIVOT].nom, "pivot_position");
    uint8_t *h = calloc(1, 0x40);
    EC(g_mem + 0xf0ac058, uint64_t) = adr(g_moteur), EC(g_moteur + 0xd0, uint64_t) = adr(g_ents), EC(g_moteur + 0xd8, uint64_t) = adr(g_comps);
    EC(g_moteur + 0xe8, uint64_t) = adr(h), EC(h + 0x38, uint64_t) = adr(g_liens);
    EC(g_vm + 0x30, uint64_t) = adr(g_appli), EC(g_appli + 0xa20, uint64_t) = adr(calloc(1, 64));
    EC(g_appli + 0x147c, float) = 1 / 60.0f, EC(g_appli + 0x1484, float) = 1, EC(g_appli + 0x148c, float) = 1;
    g_ctx = adr(g_vm);
    const char *message = NULL;
    VOIR(sar_plugin_init(&g_api, 1, &message) == 0 && g_vise_sure, "chargé : %d", g_vise_sure);
    VOIR(!reglage(R_COCKPIT) && !reglage(R_VISEUR) && !reglage(R_EPURE) && !reglage(R_INTERIEUR), "éteints au départ");
    VOIR(g_modeles_surs && g_panneaux_surs, "les fonctions du cockpit : %d %d", g_modeles_surs, g_panneaux_surs);

    essai_valeurs();
    essai_memoire();
    essai_regle();
    essai_place(), essai_entre_deux();
    essai_modeles();
    essai_radar();
    essai_viseur();
    essai_bruit_cockpit();
    printf("cockpit : %d vérifications, %d ratées\n", g_faits, g_rates);
    return g_rates != 0;
}
