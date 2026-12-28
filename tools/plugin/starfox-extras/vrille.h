// vrille.h : un chasseur ordinaire que le joueur touche à l'aile est abattu de ce coup, et tombe en roulant du côté de l'aile perdue.
// Inclus une fois, par starfox_extras.c, en dernier.
//
// Sa chute est celle du jeu : c'est lui qui l'abat à son étape suivante, le fait fumer, tomber puis éclater, compte les points et
// prévient la mission. Ici, seulement : ce coup devient le dernier (sa vie est ramenée aux dégâts du coup ; jamais plus haut, et
// les dégâts restent ceux du jeu) ; il roule du côté de l'aile touchée ; la fumée du jeu est tenue à cette aile ; sur les modèles
// qui s'y prêtent, l'aile ne se voit plus. Les quatre de Star Wolf restent à casse.h ; équipiers, amis et boss ne sont pas des
// chasseurs.
//
// Trois moments, chacun sur le fil qui l'appelle :
//   - vrille_zones() et vrille_montrer(), dans viser() (combat.h), par recenser() et casse_montrer() : sur le chasseur verrouillé,
//     les deux ailes que l'on peut choisir, et leurs marques ;
//   - sur_impact(), quand un tir touche un ennemi (apply_projectile_damage), parfois plusieurs à la fois : est-ce une aile ?
//   - vrille_passer(), à chaque étape du vaisseau du joueur, tout en haut de sur_vol() (combat.h), film ou non : ceux qui tombent.
//
// D'après les scripts du jeu (build a7730d0f) : ce gestionnaire note le tir qui touche, sans rien vérifier (+0x60 ; ses dégâts
// +0x68 ; de qui +0x6c ; quel tir +0x70 ; où +0x254), et l'étape suivante de l'ennemi le lui compte, 30 fois par seconde. Mort à
// l'étape N (mode 3), il tombe à partir de N+1 : en roulant de 8 degrés par étape si wrk3 vaut 0 ou 1, du côté que dit
// fail_rotate_clockwise ; en culbutant sinon. time0 compte ce qu'il reste de sa chute : à 0, il éclate. Entre N et N+1, tout cela
// peut encore s'écrire.
#ifndef VRILLE_H
#define VRILLE_H

#define TYPE_MOTIF 0x80df952cu       // enemy_small_patterned : les chasseurs sur rails
#define TYPE_KATINA 0x83314609u      // kt_enemy
#define TYPE_ANIMATION 0xa4f32e7cu   // enemy_animation_controller : son entité porte le modèle animé d'un vaisseau
#define NOM_ANIMATION 0xc1058f3      // « enemy_animation_controller.vscript »
#define GENRE_TRIPODE 9              // le seul chasseur dont on sache que le modèle animé a un os par aile
#define VRILLE_LARGE 150.0f          // plus loin que cela de son milieu, un coup n'est pas sur ce vaisseau
#define AILE_VISEE 32.0f             // où viser l'aile d'un chasseur quelconque, de son milieu...
#define AILE_DEBUT 14.0f             // ... et d'où à où va sa marque
#define AILE_BOUT 46.0f
#define VRILLES 12
#ifndef MODELES_MAX
#define MODELES_MAX REQUETE_MAX      // ce que tient la liste des modèles animés : autant que celle des ennemis (moins, pour les essais)
#endif

enum { CHASSEUR_MOTIF, CHASSEUR_LOUP, CHASSEUR_KATINA };
static const char *const kChasseurs[] = {"patterned", "wolf", "kt_enemy"};
static const char *const kAiles[2] = {"left", "right"};       // comme kCote

static int g_vrille_sure, g_vrille_fumee, g_vrille_os_sure;   // les fonctions du jeu qu'il y faut sont bien là : les coups ; la fumée ; l'aile cachée
static int g_vrille_toutes;                                   // (essais) RECOMP_EXTRAS_WINGS=all : l'aile de tout chasseur dont le modèle est animé
static atomic_int g_vrille_inverse, g_vrille_verifiee;        // la règle du roulis (vrille_sens) : elle est à l'envers ; le jeu l'a confirmée

typedef struct {
    Cle cle;
    uint64_t vu;               // quand son aile a été touchée (ns) ; 0 : la place est libre
    int cote, classe, genre;   // 0 l'aile gauche, 1 la droite ; CHASSEUR_... ; chno
    int tombe;                 // passes depuis qu'il tombe
    struct { int en_cours, faites; Q4 q; float roulis; } mesure;   // la règle du roulis : d'où l'on mesure, combien de fois déjà
    struct { int etat, essais; Cle cle; } fumee;                    // FUMEE_..., comme dans casse.h
    struct { uint64_t entite; int32_t gen; int essais; } modele;    // l'entité qui porte son modèle animé
} Vrille;
static Vrille g_vrilles[VRILLES];   // sous g_mx
static atomic_int g_vrilles_n;      // combien y sont

static void vrille_poser(const Vrille *v) {
    prendre();
    int j = 0, n = 0;
    for (int i = 0; i < VRILLES; i++) {   // la sienne, ou la plus vieille
        if (g_vrilles[i].vu && meme_ennemi(g_vrilles[i].cle, v->cle)) { j = i; break; }
        if (g_vrilles[i].vu < g_vrilles[j].vu) j = i;
    }
    g_vrilles[j] = *v;
    for (int i = 0; i < VRILLES; i++) n += g_vrilles[i].vu != 0;
    atomic_store(&g_vrilles_n, n);
    rendre();
}

// ------------------------------------------------------------------------------------------------------- un chasseur ordinaire ?

// Un chasseur ordinaire ? genre : chno ; camp : autre que 0, un ami (chpt de kt_enemy ; sur rails, le drapeau que cibles.h lit aussi) ;
// carte : global_mapno, les numéros de Star Fox 64.
static int vrille_chasseur(int classe, int genre, int p_no, int camp, int carte) {
    // d'après les fichiers de placement : venom, dragon, bandit, granga, tripode (9), venom de l'espace, papillon, vipère, triangles.
    // Tout le reste, non : 2 et 43 sont les Arwing des équipiers, 3 des nacelles...
    static const uint8_t kGenres[] = {0, 1, 4, 5, 9, 10, 11, 15, 54, 55};
    if (p_no >= 4 && p_no <= 7) return 0;   // Star Wolf : jamais
    if (classe == CHASSEUR_LOUP) return p_no >= 10 && p_no <= 99 && (carte == 14 || carte == 17 || carte == 18);   // Fortuna, Bolse, Secteur Z
    if (classe == CHASSEUR_KATINA) return camp == 0 && carte == 16;                                                // Katina
    if (camp) return 0;   // sur rails : pas un ami
    for (size_t i = 0; i < sizeof kGenres; i++)
        if (genre == kGenres[i]) return 1;
    return 0;
}
// Ce qu'est cet ennemi, lu chez lui. classe : CHASSEUR_..., -1 s'il n'est d'aucun des trois scripts (le reste n'est alors pas lu).
typedef struct { int classe, genre, p_no, camp, carte; } Signalement;
static int vrille_classe(uint64_t o) { return est_type(o, TYPE_MOTIF) ? CHASSEUR_MOTIF : est_type(o, TYPE_LOUP) ? CHASSEUR_LOUP : est_type(o, TYPE_KATINA) ? CHASSEUR_KATINA : -1; }
// Rend 1 pour un chasseur ordinaire.
static int vrille_reconnaitre(SarCpu *c, uint64_t vm, uint64_t o, Signalement *s) {
    *s = (Signalement){.classe = vrille_classe(o), .carte = -1};
    if (s->classe < 0) return 0;
    const uint64_t aide = objet_lie(c, vm, o, 0x188, NULL);
    s->genre = lire_i(o + 0x364), s->p_no = lire_i(o + 0x344), s->camp = s->classe == CHASSEUR_MOTIF ? (int)(lire_o(o + 0x496) & 1) : lire_i(o + 0x368);
    if (aide && lire_o(aide + 0x490) == 1) s->carte = lire_i(aide + 0x480);   // une constante de enemy_helper_singleton
    return vrille_chasseur(s->classe, s->genre, s->p_no, s->camp, s->carte);
}
// (essais) Ceux que le joueur touche et qui n'en sont pas : une ligne par valeur, pour trouver les chasseurs qui manquent à la liste.
// La plage des p_no du script « wolf » n'est qu'une supposition : ceux-là se disent aussi.
static void vrille_dire_autre(int classe, int genre, int p_no, int camp, int carte) {
    static struct { int classe, quoi, ou; } dits[64];   // sous g_mx
    static int n;
    const int star_wolf = p_no >= 4 && p_no <= 7;
    const int quoi = classe == CHASSEUR_MOTIF ? genre : classe == CHASSEUR_LOUP ? p_no : camp, ou = classe == CHASSEUR_MOTIF ? star_wolf | (camp != 0) << 1 : carte;
    int neuf = 1;
    prendre();
    for (int i = 0; i < n && neuf; i++) neuf = dits[i].classe != classe || dits[i].quoi != quoi || dits[i].ou != ou;
    if (neuf && n < 64) dits[n].classe = classe, dits[n].quoi = quoi, dits[n++].ou = ou;
    else neuf = 0;
    rendre();
    if (neuf) api->log("fighter spin-outs: not listed: %s chno %d, p_no %d, team %d, map %d", kChasseurs[classe], genre, p_no, camp, carte);
}

// ------------------------------------------------------------------------------------------------------------ choisir une aile

// Appelée par recenser() pour l'ennemi verrouillé, une fois qu'il est noté en entier (k). Un chasseur ordinaire a deux ailes à
// choisir d'un coup de stick droit, comme un vaisseau de Star Wolf et quand les siennes se choisissent (casse_zones) : les parties
// se montrent, ou l'aile est déjà choisie ; pas quand le mod verrouille de lui-même. Elles n'ont pas de vie à montrer : un coup.
static void vrille_zones(SarCpu *c, uint64_t vm, Releve *r, uint64_t o, uint64_t entite, const Candidat *k, float hauteur) {
    Signalement qui;
    if (!reglage(R_VRILLE) || !g_vrille_sure || !reglage(R_CASSE) || (reglage(R_VERROU) == 3 && !atomic_load(&g_verrou_tenu)) || !vrille_reconnaitre(c, vm, o, &qui)) return;
    const int montree = casse_montree();
    for (int i = 0; i < 2; i++) {
        Candidat z = *k;
        float t;
        z.cle.partie = z.boite = ZONE + i;
        if (!montree && !meme_cle(z.cle, r->garde->cle)) continue;
        z.malus += 0.15f, z.rayon = 30, z.vie = 0;
        if (!placer(c, vm, entite, v3(0, kCote[i] * AILE_VISEE, 0), &z.p, &t)) continue;
        z.p.z += hauteur;
        noter(r, z);
    }
}

// Appelée par casse_montrer() quand les parties se montrent et que rien d'autre n'a de marque : celles de ses deux ailes, là où
// recenser() vient de les donner à choisir (k, n). En rouge : ce coup-là l'abat. Rend leur nombre, 0 ou 2.
static int vrille_montrer(SarCpu *c, uint64_t vm, uint64_t vaisseau, const Axe *a, const Verrou *v, uint64_t o, const Candidat *k, int n, uint32_t qui, uint64_t ns, Marque *m) {
    Signalement lui;
    const Candidat *aile[2] = {NULL, NULL};
    for (int i = 0; i < n; i++)
        if (meme_ennemi(k[i].cle, v->cle) && zone(k[i].cle) && k[i].cle.partie < ZONE + 2) aile[k[i].cle.partie - ZONE] = &k[i];
    if (!aile[0] || !aile[1] || !vrille_reconnaitre(c, vm, o, &lui)) return 0;   // (celles de Star Wolf sont aussi dans la liste)
    // son milieu, et un pas vers sa droite, dans les axes du monde
    Coque q = {.p = fois(plus(aile[0]->p, aile[1]->p), 0.5f), .s = v3(1, 1, 1), .q = {0, 0, 0, 1}};
    const V3 pas = fois(moins(aile[1]->p, aile[0]->p), 0.5f / AILE_VISEE);
    const Endroit e = montrer(c, vm, vaisseau, &(Verrou){.cle = v->cle, .p = q.p, .rayon = 40}, a);
    if (!e.dedans) return 0;
    q.r = e.r / 40;
    for (int i = 0; i < 2; i++) {
        m[i].genre = MARQUE_LAME, m[i].rouge = 1, m[i].choisie = v->cle.partie == ZONE + i, m[i].cassee = 0, m[i].vue = 1;
        for (int j = 0; j < 2; j++) montrer_point(c, vm, &q, fois(pas, kCote[i] * (j ? AILE_BOUT : AILE_DEBUT)), 5, qui, ns, &m[i].s[j]);
    }
    return 2;
}

// ------------------------------------------------------------------------------------------------------------ est-ce une aile ?

// Laquelle des deux valeurs de fail_rotate_clockwise fait descendre cette aile : 0 pour la droite, pour commencer. Ce n'est qu'une
// supposition, que vrille_mesurer vérifie sur le premier qui tombe.
static int vrille_sens(int cote) { return (cote == 1) != (atomic_load(&g_vrille_inverse) != 0) ? 0 : 1; }

// Un tir du joueur vient de toucher ce chasseur, et le jeu ne l'a pas encore compté : est-ce une aile, et laquelle ?
static void vrille_juger(SarCpu *c, uint64_t vm, uint64_t moi, Cle cle, uint64_t ns) {
    Signalement qui;
    const int vie = lire_i(moi + 0x348), perte = lire_i(moi + 0x68), tir = lire_i(moi + 0x70);
    const uint64_t entite = entite_de(cle.rec);
    if (!vrille_reconnaitre(c, vm, moi, &qui)) {
        if (g_trace) vrille_dire_autre(qui.classe, qui.genre, qui.p_no, qui.camp, qui.carte);
        return;
    }
    // L'aile que le joueur a choisie, verrou tenu : c'est elle, quel que soit le tir et où qu'il touche
    Vise s;
    LIRE(s, g_vise);
    const int tenu = s.v.actif && !s.seul && frais(ns, s.ns) && meme_ennemi(s.v.cle, cle);
    const int choisie = tenu && zone(s.v.cle) && s.v.cle.partie < ZONE + 2 ? s.v.cle.partie - ZONE : -1;
    // Sinon, là où le tir a touché : de combien à droite du milieu, dans les axes du vaisseau. Un laser seulement (3 à 8 : un tir
    // chargé, une bombe, qui touchent tout autour).
    const float limite = 50 * (1 - borne((float)reglage(R_VRILLE_AILE), 20, 90) / 100);
    V3 p, e;
    Q4 q;
    const float ecart = entite && repere(c, vm, entite, &p, &q, &e) ? scalaire(moins(lire_v(moi + 0x254), p), q_tourner(q, v3(0, 1, 0))) / fabsf(e.y) : NAN;
    const int sur_aile = fabsf(ecart) >= limite && fabsf(ecart) <= VRILLE_LARGE;
    const int cote = choisie >= 0 ? choisie : reglage(R_VRILLE) == 2 && tir < 3 && sur_aile ? ecart > 0 : -1;
    if (cote >= 0) {
        const Valeur lui = valeur_composant(cle);
        if (vie > perte) ecrire_i(c, vm, &lui, P_VIE, perte);   // son étape fera le reste. Jamais plus de vie qu'il n'en a, ni d'autres dégâts
        ecrire_i(c, vm, &lui, P_SENS_CHUTE, vrille_sens(cote));
        const Vrille v = {.cle = cle, .vu = ns ? ns : 1, .cote = cote, .classe = qui.classe, .genre = qui.genre};
        vrille_poser(&v);
    }
    if (!g_trace) return;
    const char *const quoi = choisie >= 0 ? "the wing picked: shot down" : cote >= 0 ? "a wing: shot down" : reglage(R_VRILLE) == 1 ? "no wing picked" : !isfinite(ecart) ? "its place is unknown"
                             : fabsf(ecart) < limite ? "the body" : !sur_aile ? "too far aside" : "a wing, but not a laser";
    api->log("fighter spin-outs: hit on %s chno %d, p_no %d, map %d: %.1f to its right (wings from %.1f), side %s, life %d, damage %d, shot %d: %s", kChasseurs[qui.classe], qui.genre, qui.p_no,
             qui.carte, ecart, limite, cote >= 0 ? kAiles[cote] : "none", vie, perte, tir, quoi);
}

// Un tir vient de toucher un ennemi (apply_projectile_damage ; celui de enemy_base sert à bien d'autres que les chasseurs).
static void sur_impact(SarCpu *c) {
    uint64_t vm, garde[31];
    const uint64_t moi = instance(c->x[0], &vm), f = moi ? lire64(moi + 8) : 0;
    if (!moi || !reglage(R_VRILLE) || !g_vrille_sure || vrille_classe(moi) < 0 || !bonne(f) || objet_de(f, lire_i(f + 0x40)) != moi) {
        api->call_original(c);
        return;
    }
    const int mode = lire_i(moi + 0x3c), deja = lire_i(moi + 0x60);
    api->call_original(c);
    const int de = lire_i(moi + 0x6c);
    const uint64_t ns = maintenant_ns();
    // en vie, sans autre coup en attente, touché par le joueur (comme film_guetter), et pour de bon ; seul : à plusieurs, tout est au jeu
    if (mode != 2 || deja || !lire_i(moi + 0x60) || (de != 1 && de != 105 && de != 111) || lire_i(moi + 0x68) <= 0 || a_plusieurs(ns / 1000000u)) return;
    memcpy(garde, c->x, sizeof garde);
    vrille_juger(c, vm, moi, (Cle){f, lire_i(f + 0x40), -1}, ns);
    memcpy(c->x, garde, sizeof garde);
}

// ------------------------------------------------------------------------------------------------------------ ceux qui tombent

// roll_ang, en degrés : un réel, à en juger par ses voisins ; un entier s'il n'en a pas l'air. (Dit des deux façons au journal.)
static float vrille_roulis(uint64_t o) {
    const float x = lire_f(o + 0x90);
    return !lire_i(o + 0x90) || (fabsf(x) > 0.001f && fabsf(x) < 1e6f) ? x : (float)lire_i(o + 0x90);
}
// La règle du roulis, vérifiée dans le jeu : la rotation de l'entité quand la mesure commence, puis quand roll_ang a changé de 12
// degrés ou plus ; de l'une à l'autre, l'angle autour de l'avant du vaisseau (-x). Positif : c'est l'aile droite qui descend. Si ce
// n'est pas la bonne, la règle est à l'envers : pour celui-ci, tout de suite, et pour tous les suivants. Si roll_ang ne se lit pas
// comme on le croit, cet angle suffit, tant que le vaisseau roule (en culbutant, son entité tourne autrement). ecrit : le sens
// vient d'être réécrit, la mesure repart de là.
static void vrille_mesurer(SarCpu *c, uint64_t vm, uint64_t o, const Valeur *lui, Vrille *v, int ecrit) {
    Q4 q;
    const float roulis = vrille_roulis(o);
    if (v->mesure.faites >= 2 || !rotation(c, vm, v->cle.rec, &q)) return;   // deux par vaisseau : après l'avoir retournée, encore une
    if (!v->mesure.en_cours || ecrit) {
        v->mesure.en_cours = 1, v->mesure.q = q, v->mesure.roulis = roulis;
        return;
    }
    const Q4 d = q_fois(q, q_inverse(v->mesure.q));
    const float angle = replier(2 * DEG * atan2f(scalaire(v3(d.x, d.y, d.z), q_avant(v->mesure.q)), d.w));
    const int chute = lire_i(o + 0x35c), roule = chute == 0 || chute == 1;
    if (!(fabsf(replier(roulis - v->mesure.roulis)) >= 12) && !(roule && fabsf(angle) >= 12)) return;
    v->mesure.faites++, v->mesure.en_cours = 0;
    if (!(fabsf(angle) >= 4)) {   // son entité ne roule pas avec lui : rien à en dire
        if (g_trace) api->log("fighter spin-outs: roll rule: can't tell, roll_ang %.1f -> %.1f but the ship turned %.1f degrees about its nose", v->mesure.roulis, roulis, angle);
        return;
    }
    const int sens = lire_i(o + 0x3a4);
    if ((angle > 0) == (v->cote == 1)) {
        if (!atomic_exchange(&g_vrille_verifiee, 1))
            api->log("fighter spin-outs: roll rule confirmed: fail_rotate_clockwise %d drops the %s wing (roll_ang %.1f -> %.1f, %.1f degrees about the nose)%s", sens, kAiles[v->cote],
                     v->mesure.roulis, roulis, angle, atomic_load(&g_vrille_inverse) ? ", the other way round from the first guess" : "");
        return;
    }
    atomic_fetch_xor(&g_vrille_inverse, 1), atomic_store(&g_vrille_verifiee, 0);
    ecrire_i(c, vm, lui, P_SENS_CHUTE, vrille_sens(v->cote));
    api->log("fighter spin-outs: roll rule learned: fail_rotate_clockwise %d drops the %s wing, not the %s one (roll_ang %.1f -> %.1f, %.1f degrees about the nose): now %d for this ship and the next",
             sens, kAiles[!v->cote], kAiles[v->cote], v->mesure.roulis, roulis, angle, vrille_sens(v->cote));
}

// La fumée que le jeu vient de lui donner : reprise, et tenue à son aile tant qu'il tombe. Une requête ne la voit parfois que plus
// tard ; un chasseur sur rails peut ne pas en avoir.
static void vrille_fumer(SarCpu *c, uint64_t vm, uint64_t o, uint64_t entite, Vrille *v) {
    if (!g_vrille_fumee || v->fumee.etat == FUMEE_PERDUE) return;
    if (v->fumee.etat != FUMEE_TENUE) {
        uint64_t transf = 0;
        int n = 0;
        if (objet_lie(c, vm, o, 0xf8, &transf) && fumee_prendre(c, vm, transf, 0, &v->fumee.cle, &n)) {
            v->fumee.etat = FUMEE_TENUE;
            if (g_trace) api->log("fighter spin-outs: smoke on the %s wing after %d frames", kAiles[v->cote], v->fumee.essais);
        } else if (++v->fumee.essais > 30) {
            v->fumee.etat = FUMEE_PERDUE;
            if (g_trace) api->log("fighter spin-outs: no smoke found for this one, %d%s trails in the game", n, n >= TRAINEES_MAX ? " or more" : "");
        }
    }
    if (v->fumee.etat == FUMEE_TENUE && !fumee_tenir(c, vm, entite, v->fumee.cle, v3(0, kCote[v->cote] * 30, 0))) v->fumee.etat = FUMEE_PERDUE;
}

// L'entité qui porte le modèle animé de ce vaisseau : celle de son enemy_animation_controller. Il est dans un autre petit arbre, celui
// de ce que l'on voit du vaisseau : on le trouve par sa place, le plus proche à moins de 60. *n : combien le jeu en a. S'il en a plus
// que la liste n'en tient (*n vaut alors MODELES_MAX), le sien n'y est peut-être pas : aucun n'est pris, plutôt que celui d'un autre.
static uint64_t vrille_modele(SarCpu *c, uint64_t vm, V3 ici, float *ecart, int *n) {
    static uint64_t f[MODELES_MAX];   // un seul fil à la fois : la passe est celle du vaisseau du joueur
    uint64_t mieux = 0;
    *ecart = 60, *n = requete(c, vm, TYPE_ANIMATION, NOM_ANIMATION, 0, f, MODELES_MAX);
    if (*n >= MODELES_MAX) return 0;
    for (int j = 0; j < *n; j++) {
        V3 p;
        const uint64_t o = bonne(f[j]) ? objet_de(f[j], lire_i(f[j] + 0x40)) : 0, e = est_type(o, TYPE_ANIMATION) ? entite_de(f[j]) : 0;
        if (!e || !position(c, vm, e, &p) || !(norme(moins(p, ici)) < *ecart)) continue;
        *ecart = norme(moins(p, ici)), mieux = e;
    }
    return mieux;
}
// L'aile perdue ne se voit plus : son os est réduit à rien, comme le jeu cache ceux d'Andross (hide_bone). Sur le tripode seulement,
// tant que l'on ne sait pas quels autres modèles ont ces os. Le moteur garde sans doute ce qu'on lui a donné : redit quand même à
// chaque passe.
static void vrille_cacher(SarCpu *c, uint64_t vm, uint64_t entite, Vrille *v) {
    static const char *const kOs[2] = {"wing_l_bind", "wing_r_bind"};   // l'os gauche est-il à sa gauche (-y) ? À voir dans le jeu
    if (!reglage(R_VRILLE_OS) || !g_vrille_os_sure || !(g_vrille_toutes || (v->classe == CHASSEUR_MOTIF && v->genre == GENRE_TRIPODE))) return;
    if (!v->modele.entite && v->modele.essais < 3) {
        V3 ici;
        float ecart = 0;
        int n = 0;
        const uint64_t e = position(c, vm, entite, &ici) ? vrille_modele(c, vm, ici, &ecart, &n) : 0;
        if (e) v->modele.entite = e, v->modele.gen = lire_i(e + 0x50);
        else v->modele.essais++;
        if (g_trace && n >= MODELES_MAX && v->modele.essais == 3)
            api->log("fighter spin-outs: wing off: %s chno %d, %d animated models or more in the game: the list is cut, none taken", kChasseurs[v->classe], v->genre, n);
        else if (g_trace && (e || v->modele.essais == 3))
            api->log("fighter spin-outs: wing off: %s chno %d, %d animated models in the game, %s%s (%.0f away)", kChasseurs[v->classe], v->genre, n, e ? "bone " : "none near this one",
                     e ? kOs[v->cote] : "", ecart);
    }
    const uint64_t e = v->modele.entite;
    if (!e || lire_i(e + 0x50) != v->modele.gen) return;   // jamais sans elle
    const uint64_t nom = (uint64_t)(uintptr_t)kOs[v->cote];
    const V3 rien = {0, 0, 0};
    const Q4 droit = {0, 0, 0, 1};
    const Valeur a[7] = {valeur(0xf, &nom, sizeof nom), valeur_entite(e), f_entier(1), valeur(6, &rien, sizeof rien), valeur(7, &droit, sizeof droit), valeur(6, &rien, sizeof rien), nulle(4)};
    Valeur r;
    moteur(c, F_OS, vm, a, &r);
}

// L'un d'eux, à cette passe. Rend 0 quand il n'y a plus rien à en faire.
static int vrille_suivre(SarCpu *c, uint64_t vm, Vrille *v) {
    const uint64_t o = objet_de(v->cle.rec, v->cle.gen), entite = o ? entite_de(v->cle.rec) : 0;
    const int mode = o ? lire_i(o + 0x3c) : 0;
    if (mode == 2 && lire_i(o + 0x60)) return 1;   // son étape n'a pas encore compté le coup
    if (mode != 3 || !entite) {                    // sa fumée, lâchée, s'éteint d'elle-même
        if (!g_trace) return 0;
        if (!o) api->log("fighter spin-outs: %llx is gone, after falling for %d frames", (unsigned long long)v->cle.rec, v->tombe);
        else if (mode == 2) api->log("fighter spin-outs: %llx survived the hit on its wing, life %d: another shot took its place, or the mission protects it", (unsigned long long)v->cle.rec, lire_i(o + 0x348));
        else api->log("fighter spin-outs: %llx left alone, mode %d", (unsigned long long)v->cle.rec, mode);
        return 0;
    }
    const Valeur lui = valeur_composant(v->cle);
    const int sens = vrille_sens(v->cote), ecrit = lire_i(o + 0x3a4) != sens;
    if (!v->tombe++) {   // abattu : le jeu vient de choisir comment il tombe, et combien de temps
        const int chute = lire_i(o + 0x35c), reste = lire_i(o + 0x328);
        craquer();
        if (chute >= 2) ecrire_i(c, vm, &lui, P_CHUTE, 0);                                    // en roulant, pas en culbutant
        if (v->classe != CHASSEUR_MOTIF && reste == 0) ecrire_i(c, vm, &lui, P_TEMPS0, 50);   // à 0, il éclaterait à sa prochaine étape, sans tomber
        if (g_trace)
            api->log("fighter spin-outs: %s %llx goes down, %s wing first: wrk3 %d, time0 %d, roll_ang %.1f (as an integer %d), fail_rotate_clockwise %d, wanted %d", kChasseurs[v->classe],
                     (unsigned long long)v->cle.rec, kAiles[v->cote], chute, reste, lire_f(o + 0x90), lire_i(o + 0x90), lire_i(o + 0x3a4), sens);
    }
    if (ecrit) ecrire_i(c, vm, &lui, P_SENS_CHUTE, sens);
    vrille_mesurer(c, vm, o, &lui, v, ecrit);
    vrille_fumer(c, vm, o, entite, v);
    vrille_cacher(c, vm, entite, v);
    return 1;
}

// À chaque étape du vaisseau du joueur (moi : celui dont c'est l'étape), tant qu'il y en a. De lui seul : sur_vol est l'étape de chaque
// véhicule, or tout ici se compte en passes, et deux véhicules à la fois, chacun sur son fil, liraient et rendraient les mêmes places.
// L'option ôtée, ou quelqu'un d'autre qui vole aussi : tous oubliés, sans plus rien écrire ; le jeu finit seul ce qu'il a commencé.
static void vrille_passer(SarCpu *c, uint64_t vm, uint64_t moi) {
    uint64_t fiche = 0;
    if (!atomic_load(&g_vrilles_n) || !objet_lie(c, vm, moi, 0xa0, &fiche) || fiche != atomic_load(&g_etat_joueur)) return;   // comme avant_vol
    const int permis = reglage(R_VRILLE) && g_vrille_sure && !a_plusieurs(maintenant_ms());
    for (int i = 0; i < VRILLES; i++) {
        Vrille v;
        LIRE(v, g_vrilles[i]);
        if (!v.vu) continue;
        const int reste = permis && vrille_suivre(c, vm, &v);
        prendre();
        if (g_vrilles[i].vu == v.vu && meme_ennemi(g_vrilles[i].cle, v.cle)) {   // sinon, un autre coup a pris cette place entre-temps
            if (reste) g_vrilles[i] = v;
            else g_vrilles[i].vu = 0, atomic_fetch_sub(&g_vrilles_n, 1);
        }
        rendre();
    }
}
#endif
