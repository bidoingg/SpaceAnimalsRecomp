// combat.h : verrouiller une cible et la suivre, incliner les tirs vers elle, ralentir le jeu. Inclus une fois, par
// starfox_extras.c, après cibles.h. Les calculs sont dans visee.h ; ici, ce qui les relie au jeu, à la manette et à l'écran.
//
// Quatre moments, chacun sur le fil qui l'appelle :
//   - viser(), à chaque passage du réticule du joueur : choisit et suit la cible, et dit où la montrer ;
//   - sur_vol(), juste avant que le vaisseau lise ses commandes : aide le joueur qui pousse vers elle ;
//   - sur_tir(), à la naissance de chaque tir : l'incline vers elle ;
//   - sur_presentation(), à chaque image : la vitesse du jeu, écrite de ce seul endroit, qui tourne aussi quand plus aucun
//     script ne passe (chargement, menus) et la ramène alors à 1.
//
// Ni les points de vie ni les dégâts ne sont touchés ici (casse.h, si) : un tir incliné doit atteindre la cible comme un autre.
#ifndef COMBAT_H
#define COMBAT_H

// ------------------------------------------------------------------------------------------------ ce que les fils partagent

typedef struct {        // publié par le réticule du joueur
    uint64_t ns;        // quand ; 0 : jamais
    int pilote;         // le joueur volait
    int cherche;        // une cible est demandée, aucune n'est à portée
    uint64_t depuis;    // et depuis quand (ns)
    int seul;           // prise par le mod de lui-même (mode automatique, bouton relâché)
    int atteint;        // un tir parti maintenant l'atteindrait
    int permis;         // la visée est allumée, et peut servir là, maintenant
    Verrou v;
    Voie voie;          // vers la cible, ou à côté de ce qui gêne
    V3 axe;             // la ligne du réticule
    float vie;          // de la cible, de 0 à 1 ; -1 : inconnue
    Suite cible, reticule;
} Vise;
typedef struct {        // publié par le vaisseau du joueur
    uint64_t ns;
    int genre, libre, fige;
    V3 pos, rail;       // rail : le sens de son trajet
    V3 milieu;          // et où passe ce trajet
} Vaisseau;
typedef struct {        // publié par le ralenti
    float f, reserve;
    int actif, sans_fin, refuse;
    uint64_t change;    // la dernière fois qu'il a commencé, fini, ou qu'il a été refusé (ns)
} Montre;

static atomic_flag g_mx = ATOMIC_FLAG_INIT;   // tenu le temps d'une copie
static Vise g_vise;
static Vaisseau g_vaisseau;
static Montre g_montre = {.f = 1, .reserve = 1};

static void prendre(void) {
    while (atomic_flag_test_and_set_explicit(&g_mx, memory_order_acquire)) {}
}
static void rendre(void) { atomic_flag_clear_explicit(&g_mx, memory_order_release); }
#define PUBLIER(ou, quoi) do { prendre(); (ou) = (quoi); rendre(); } while (0)
#define LIRE(quoi, ou) do { prendre(); (quoi) = (ou); rendre(); } while (0)

static _Atomic uint64_t g_etat_joueur;                  // la fiche de l'état du vaisseau du joueur : le reconnaît ailleurs
static _Atomic uint64_t g_entite;                       // et l'entité de ce vaisseau : ses armes la nomment
static atomic_int g_a_rendre;                           // quelque chose est encore prêté au jeu : sa cible, le stick, la tourelle
static atomic_int g_verrou_tenu, g_verrou_mis;          // le bouton de la visée : tenu ; mis (un appui sur deux)
static atomic_int g_geste;                              // un coup de stick droit : -1 à gauche, 1 à droite
static atomic_int g_verrouille;                         // une cible est verrouillée par le joueur : ses coups de stick en changent
static _Atomic uint64_t g_verrouille_ms;                // la dernière fois qu'une l'était
static atomic_int g_rapport = 1778;                     // largeur / hauteur de l'image, en millièmes
static int g_son_visee[SONS_VISEE];

// AIDE : quand le joueur pousse vers sa cible, et que la voie est libre, le vaisseau s'y pose ; sans lui, rien.
// SEUL : le vaisseau tourne avec sa cible tout seul, en évitant ce qui est devant. Dans les vols d'essai, il lui est encore
// arrivé de toucher un long ennemi, ou ce qui éclate en mourant : seulement pour des essais (-DSUIVRE=2).
enum { SANS, AIDE, SEUL };
#ifndef SUIVRE
#define SUIVRE AIDE
#endif
#define FINIR 180         // la cible perdue, combien d'étapes du jeu il garde le vaisseau de ce qui est devant : 3 s, plus au ralenti
#define FINIR_LACHE 90    // et si le joueur a lâché le bouton
#define FRAIS 300000000ull   // ns : au-delà, ce qui a été publié est vieux (au plus lent, une étape dure 83 ms)
static int frais(uint64_t t, uint64_t quand) { return quand && (int64_t)(t - quand) < (int64_t)FRAIS; }

static void sonner(int quel) {
    const float v = (float)reglage(R_VOLUME) / 100.0f;
    if (hud && v > 0 && g_son_visee[quel]) hud->sound_play(g_son_visee[quel], v * v, 0);
}

// ---------------------------------------------------------------------------------------------------------- choisir, suivre

#define LASER_LIBRE 5900.0f       // en zone ouverte, les lasers de l'Arwing vivent plus longtemps
#define LASER_SOUSMARIN 6130.0f

static float portee_laser(const Vaisseau *w) {
    return w->genre == BLUE_MARINE ? LASER_SOUSMARIN : w->genre == ARWING && w->libre ? LASER_LIBRE : LASER_PORTEE;
}
static uint32_t empreinte(Cle k) {
    const uint32_t h = (uint32_t)(k.rec >> 3) * 2654435761u ^ (uint32_t)k.gen * 40503u ^ (uint32_t)(k.partie + 1) * 97u;
    return h ? h : 1;
}

#define TYPE_CAMERA 0x80297e8bu    // arwing_player_camera
static int est_type(uint64_t o, uint32_t nom) { return o && lire_u(lire64(o) + 0x30) == nom; }
// Vue de l'intérieur, l'image penche avec le vaisseau : la rotation de l'œil du pilote ; 0 : la vue est dehors, ou un autre véhicule
static int oeil_pilote(SarCpu *c, uint64_t vm, uint64_t vaisseau, Q4 *q) {
    const uint64_t cam = vaisseau ? objet_lie(c, vm, vaisseau, 0x130, NULL) : 0;
    if (!est_type(cam, TYPE_CAMERA) || !(lire_o(cam + 0xe9) & 1)) return 0;
    memcpy(q, sar_guest_ptr(cam + 0x18c), sizeof *q);
    return fabsf(q->x * q->x + q->y * q->y + q->z * q->z + q->w * q->w - 1) < 0.02f;
}
// Sa vie, de 0 à 1 : le plus que l'on en ait vu est plein, même si elle a été lâchée entre-temps ; -1 : inconnue. Un seul fil.
static float vie_de(const Verrou *v) {
    static struct { Cle cle; int boite, max; } vues[48];   // d'un boss pris en entier, c'est la vie de la partie visée
    static unsigned n;
    if (v->vie_max <= 0 || v->vie < 0) return -1;
    if (zone(v->cle)) return borne((float)v->vie / fmaxf((float)reglage(R_AILE), 1), 0, 1);   // casse : son plein est un réglage, qui peut changer
    unsigned k = 0;
    while (k < 48 && !(vues[k].max && vues[k].boite == v->boite && meme_cle(vues[k].cle, v->cle))) k++;
    if (k == 48) k = n++ % 48, vues[k].cle = v->cle, vues[k].boite = v->boite, vues[k].max = v->vie_max;
    if (v->vie > vues[k].max) vues[k].max = v->vie;
    return (float)v->vie / (float)vues[k].max;
}
// Où montrer la cible : son point visé et sa taille à l'écran, ou de quel côté elle est.
static Endroit montrer(SarCpu *c, uint64_t vm, uint64_t vaisseau, const Verrou *v, const Axe *a) {
    Endroit e = {.qui = empreinte(v->cle)};
    float p[3], q[3];
    const V3 d = unitaire(moins(v->p, a->o)), cote = unitaire(vectoriel(d, v3(0, 0, 1)));
    e.dedans = projeter(c, vm, v->p, p);
    if (e.dedans) {
        const V3 haut = fois(vectoriel(cote, d), p[1] < 0.5f ? -v->rayon : v->rayon);   // vers le milieu : hors de l'image, le moteur rend le bord
        const int ok = projeter(c, vm, plus(v->p, haut), q);
        const float dx = (q[0] - p[0]) * (float)atomic_load(&g_rapport) / 1000.0f, dy = q[1] - p[1];
        e.x = p[0], e.y = p[1], e.r = ok ? sqrtf(dx * dx + dy * dy) : 0.1f;
    } else {
        Q4 q0;
        float dl = -replier(lacet_de(d) - lacet_de(a->d)), dt = tangage_de(a->d) - tangage_de(d);
        if (oeil_pilote(c, vm, vaisseau, &q0)) {   // l'avant est -x, la droite +y, le haut +z
            const V3 vu = q_tourner((Q4){-q0.x, -q0.y, -q0.z, q0.w}, d);
            dl = vu.y * DEG, dt = -vu.z * DEG;
        }
        const float n = sqrtf(dl * dl + dt * dt);
        e.ax = n > 0.01f ? dl / n : 0, e.ay = n > 0.01f ? dt / n : 1;
    }
    return e;
}

static void casse_montrer(SarCpu *c, uint64_t vm, uint64_t vaisseau, const Axe *a, const Verrou *v, int seul, const Candidat *k, int n, uint64_t ns);   // casse.h
static void casse_verrou(Verrou *v, const Candidat *k, int n);
// À chaque passage du réticule du joueur. bons : ses deux cadres sont connus ; ecran : où est le lointain, NULL hors de l'image.
// nouveau : un autre vaisseau que la dernière fois (un niveau commence) ; rien ne reste verrouillé.
static void viser(SarCpu *c, uint64_t vm, uint64_t moi, int pilote, int nouveau, int bons, V3 pres, V3 loin, const float *ecran, uint64_t ns) {
    static Verrou v;
    static Candidat cibles[CIBLES_MAX];
    static int seul_avant;
    static Vise s;
    s.ns = ns, s.pilote = pilote;
    static V3 avant;
    static float vitesse, tourne, monte;
    static V3 rail;
    static Ecart ecart;
    static uint64_t large;   // la dernière fois qu'il a passé 700 de côté, dans son couloir
    static uint64_t haute;   // 620 de haut
    static int finir;        // plus de cible, mais le suivi a pu mettre le vaisseau en face de quelque chose : encore tant d'étapes, il l'en écarte
    if (nouveau) memset(&g_vues, 0, sizeof g_vues), vitesse = tourne = monte = 0, large = haute = 0, finir = 0, v = (Verrou){0}, s.v = v, s.cherche = 0, atomic_store(&g_verrou_mis, 0);
    if (!pilote || !bons) {   // pause, cinématique : la cible attend, rien n'est montré
        atomic_store(&g_verrouille, 0);
        s.pilote = 0;
        PUBLIER(g_vise, s);
        return;
    }
    const Endroit r = {.x = ecran ? ecran[0] : 0, .y = ecran ? ecran[1] : 0, .dedans = ecran != NULL, .qui = 1};
    suite_ajouter(&s.reticule, ns, &r);
    s.axe = unitaire(moins(loin, pres));   // toujours : le radar du cockpit s'oriente dessus

    const int mode = reglage(R_VERROU), tenu = atomic_load(&g_verrou_tenu), geste = atomic_exchange(&g_geste, 0);
    const int permis = g_vise_sure && mode && !a_la_souris() && !a_plusieurs(ns / 1000000u);
    s.permis = permis;
    const int voulu = permis && (mode == 1 ? tenu : mode == 2 ? atomic_load(&g_verrou_mis) : 1);
    const int seul = mode == 3 && !tenu;
    const Verrou etait = v;
    int fait = V_RIEN;
    if (finir > 0) finir--;
    if ((!voulu || seul) && finir > FINIR_LACHE) finir = FINIR_LACHE;
    if (!permis) finir = 0;
    if (!voulu && !v.actif && !finir) {
        v.depuis = 0, g_vues.depuis = g_etape + 1;
        s.v = v, s.cherche = 0, s.seul = 0, s.atteint = 0, s.voie = (Voie){0};
    } else {
        Vaisseau w;
        LIRE(w, g_vaisseau);
        const float portee = w.genre == BLUE_MARINE ? 7000.0f : w.libre ? 14000.0f : 9000.0f;
        const float tl = replier(lacet_de(w.rail) - lacet_de(rail)) / ETAPE, tt = (tangage_de(w.rail) - tangage_de(rail)) / ETAPE;
        if (fabsf(tl) < 120 && fabsf(tt) < 120) tourne += 0.1f * (tl - tourne), monte += 0.1f * (tt - monte);
        else tourne = monte = 0;
        rail = w.rail;
        Axe a = {.d = unitaire(moins(loin, pres)), .portee = portee * borne((float)reglage(R_PORTEE), 50, 150) / 100.0f, .laser = portee_laser(&w),
                 .rails = !w.libre, .fige = w.fige, .glisse = w.genre == ARWING && !w.libre && frais(ns, w.ns) && fini(w.rail), .couloir = w.genre != LANDMASTER && !w.libre && frais(ns, w.ns) && fini(w.rail), .rail = w.rail, .milieu = w.milieu, .tourne = tourne, .monte = monte,
                 .vire = !frais(ns, w.ns) || !fini(w.rail) || w.genre == LANDMASTER ? 0 : w.genre == BLUE_MARINE ? VIRE_SOUSMARIN : w.libre ? 55 : 69};
        a.o = frais(ns, w.ns) ? w.pos : moins(pres, fois(a.d, 1200));
        if (a.glisse && norme(moins(a.o, a.milieu)) < 2500) {   // jusqu'où va son couloir, ici ? Il l'apprend en y allant
            const V3 e = moins(a.o, a.milieu), cote = unitaire(vectoriel(a.rail, v3(0, 0, 1)));
            if (fabsf(scalaire(e, cote)) > 710) large = ns;
            if (fabsf(scalaire(e, vectoriel(cote, a.rail))) > 622) haute = ns;
        }
        a.large = large && ns - large < 6000000000u, a.haute = haute && ns - haute < 6000000000u;
        const float normale = w.genre == BLUE_MARINE ? 400 : 1200, va = norme(moins(a.o, avant)) / ETAPE;
        if (vitesse < 1) vitesse = normale;
        if (va > normale / 4 && va < 6000) vitesse += 0.1f * (va - vitesse);
        avant = a.o;
        static uint64_t axe_dit;
        if (g_trace && ns - axe_dit > 2000000000u) {
            const V3 x = moins(pres, a.o);
            api->log("check axis: the near frame is %.0f ahead of the ship, the far one %.0f, their line passes %.0f from it%s", scalaire(x, a.d),
                     scalaire(moins(loin, a.o), a.d), norme(moins(x, fois(a.d, scalaire(x, a.d)))), frais(ns, w.ns) ? "" : " (no news of the ship)");
            axe_dit = ns;
        }
        const int vus = voulu || finir ? recenser(c, vm, &a, &v, reglage(R_PARTIES), cibles) : 0, n = voulu ? vus : 0;   // il compte aussi les obstacles
        casse_verrou(&v, cibles, n);   // casse
        const uint64_t vaisseau = n || finir || v.actif ? objet_lie(c, vm, moi, 0x50, NULL) : 0, armes = vaisseau ? objet_lie(c, vm, vaisseau, 0x100, NULL) : 0;
        if (armes && g_trace) dire_constantes(armes);
        if (armes) regarder(c, vm, armes, &a, &v, cibles, n);
        a.morte = v.actif && !en_vie(v.cle);
        fait = verrou_avancer(&v, &a, cibles, n, voulu, seul, seul ? 0 : geste);
        if (g_trace && v.actif && etait.actif && meme_cle(v.cle, etait.cle) && (v.vie != etait.vie || v.ferme != etait.ferme))
            api->log("check target life: part %d, %d -> %d%s", v.cle.partie, etait.vie, v.vie, v.ferme ? ", closed" : v.bombe ? ", bombs only" : "");
        const int cherche = voulu && !v.actif;
        if (cherche && !s.cherche) s.depuis = ns;
        s.v = v, s.vie = v.actif ? vie_de(&v) : -1, s.cherche = cherche, s.seul = seul;
        s.atteint = v.actif && !v.ferme && !v.bombe && !v.cachee && v.dist - v.rayon < portee_laser(&w) && v.angle <= (float)reglage(R_FLECHIR) + 1;
        if (!v.actif || seul || !n || fait != V_RIEN) ecart = (Ecart){0};
        const int tenue = v.actif && !seul;
        if (tenue) finir = 0;
        else if (SUIVRE == SEUL && etait.actif && !seul_avant && permis) finir = voulu && !seul ? FINIR : FINIR_LACHE;
        if (!tenue && finir && a.vire > 0 && armes) {   // tout droit devant lui, comme si rien ne le menait : si c'est libre, il ne fait rien
            const Verrou devant = {.p = plus(a.o, fois(a.rails ? a.rail : a.d, 8000))};
            chercher_voie(c, vm, armes, &a, &devant, vitesse, 1, NULL, &s.voie);
        } else if (SUIVRE == SANS || !tenue || (!n && !v.perdu)) s.voie = (Voie){0};
        else if (SUIVRE == AIDE) chercher_voie(c, vm, armes, &a, &v, vitesse, 0, NULL, &s.voie);
        else chercher_voie(c, vm, armes, &a, &v, vitesse, w.genre != LANDMASTER, w.genre != LANDMASTER && reglage(R_FLECHIR) >= 8 ? &ecart : NULL, &s.voie);
        if (v.actif) {
            const Endroit e = montrer(c, vm, vaisseau, &v, &a);
            suite_ajouter(&s.cible, ns, &e);
        }
        casse_montrer(c, vm, vaisseau, &a, &v, seul, cibles, n, ns);   // casse
        if (v.actif && !seul && (fait == V_PRIS || (fait == V_RIEN && seul_avant))) sonner(SON_VERROU);
        else if (v.actif && !seul && fait == V_CHANGE) sonner(SON_SUIVANTE);
        if (hud) hud->show(400);
    }
    if (g_trace && fait != V_RIEN) {
        const char *const cause = !voulu ? "the button" : etait.actif && geste ? "a flick" : etait.actif && !en_vie(etait.cle) ? "the last one is gone"
                                  : etait.cachee > 12 ? "something hides the last one" : etait.perdu ? "the last one is no longer listed" : etait.actif ? "the last one is out of the way" : "none before";
        const uint64_t o = fait == V_LACHE ? 0 : objet_de(v.cle.rec, v.cle.gen);
        if (!o) api->log("target released: %llx part %d after %d steps, %.0f away, %.1f degrees off (%s)", (unsigned long long)etait.cle.rec, etait.cle.partie,
                         etait.age, etait.dist, etait.angle, cause);
        else api->log("target %s: %llx part %d, %.0f away, %.1f degrees off, life %d%s%s (%s): %.40s, kind %d, height %.0f, life field %d, at (%.0f, %.0f, %.0f), on screen %d (%.3f, %.3f) %.3f",
                      fait == V_PRIS ? "locked" : "changed", (unsigned long long)v.cle.rec, v.cle.partie, v.dist, v.angle, v.vie, v.ferme ? ", closed" : "",
                      seul ? ", by itself" : "", cause, nom_type(lire64(o)), lire_i(o + 0x364), lire_f(o + 0xa0), lire_i(o + 0x348), v.p.x, v.p.y, v.p.z,
                      s.cible.b.dedans, s.cible.b.x, s.cible.b.y, s.cible.b.r);
    }
    seul_avant = seul && v.actif;
    atomic_store(&g_verrouille, v.actif && !seul);
    if (v.actif && !seul) atomic_store(&g_verrouille_ms, ns / 1000000u);
    PUBLIER(g_vise, s);
}

// -------------------------------------------------------------------------------------------------------- avec le vaisseau

// Le composant désigné par une référence de `chez` ; 0 : aucun
static int lien(SarCpu *c, uint64_t vm, uint64_t chez, uint32_t champ, Valeur *v) {
    memcpy(v, sar_guest_ptr(chez + champ), sizeof *v);
    return v->o[16] == 0x12 && resoudre(c, vm, chez, v);
}
static uint64_t objet_du(const Valeur *v) {
    uint64_t f;
    int32_t gen;
    memcpy(&f, v->o, sizeof f), memcpy(&gen, v->o + 8, sizeof gen);
    return objet_de(f, gen);
}
static uint64_t fiche_du(const Valeur *v) {
    uint64_t f;
    memcpy(&f, v->o, sizeof f);
    return f;
}
// Écrit une propriété d'un autre composant : par la fonction du moteur, qui garde pour chaque fil une copie de ce qu'il
// modifie. Une écriture directe en mémoire s'y perdrait.
static void ecrire(SarCpu *c, uint64_t vm, const Valeur *composant, int p, const Valeur *v) {
    Valeur rien;
    c->x[8] = (uint64_t)(uintptr_t)&rien;
    api->call(c, fonction(F_ECRIRE), 5, vm, (uint64_t)(uintptr_t)composant, g_main + kProprietes[p].nom, (uint64_t)kProprietes[p].cle,
              (uint64_t)(uintptr_t)v);
}
static Valeur valeur_cible(const Verrou *v) {   // NULL : personne
    struct { uint64_t rec; int32_t gen; } r = {v ? v->cle.rec : 0, v ? v->cle.gen : -1};
    return valeur(0x12, &r, 12);
}

// Le jeu a son propre verrouillage, pour le tir chargé seulement : sa marque, son bruit et un tir qui suit la cible. On lui
// donne la nôtre pendant que le joueur charge ; tout le temps dans le Blue Marine, dont les torpilles la cherchent sans
// charge. Pas pour une partie de boss : le tir irait au milieu du boss (voir sur_tir).
static Cle g_mise;   // celle que le jeu a de nous
static void prevenir_le_jeu(SarCpu *c, uint64_t vm, uint64_t moi, int genre, uint64_t etat, const Verrou *v) {
    static uint64_t chez;
    Valeur combat;
    if (!lien(c, vm, moi, 0x100, &combat)) return;
    if (fiche_du(&combat) != chez) chez = fiche_du(&combat), g_mise = (Cle){0};
    const float charge = lire_f(etat + 0xc4);
    const int veut = v && (v->cle.partie < 0 || zone(v->cle)) && !v->perdu && (genre == BLUE_MARINE || charge >= (g_mise.rec ? 0.10f : 0.45f));
    if (veut ? meme_ennemi(g_mise, v->cle) : !g_mise.rec) return;
    const Valeur x = valeur_cible(veut ? v : NULL);
    ecrire(c, vm, &combat, P_CIBLE, &x);
    g_mise = veut ? v->cle : (Cle){0};
    if (g_trace) api->log("charged shot target: %llx (charge %.2f)", (unsigned long long)g_mise.rec, charge);
}

static struct { uint64_t ns; float x, y; Valeur entree; } g_tourelle;   // sous g_mx : ce que la tourelle du Landmaster doit lire

// Le stick du joueur, lissé (-1 à 1) : par le moteur, car le fil peut en avoir une copie plus récente que la mémoire.
static int lire_stick(SarCpu *c, uint64_t vm, const Valeur *entree, float xy[2]) {
    Valeur v;
    propriete(c, vm, entree, P_STICK, &v);
    memcpy(xy, v.o, 2 * sizeof *xy);
    return v.o[16] == 5 && isfinite(xy[0]) && isfinite(xy[1]);
}

// (essais) Pourquoi ce vaisseau est laissé tranquille : toutes les 2 s au plus, avec le nombre de fois
static void laisse(int genre, int raison) {   // une ligne toutes les 2 s au plus pour chaque raison : les équipiers n'en cachent aucune
    static const char *const dits[] = {"its state can't be reached", "not the ship of the reticle", "no reticle has flown yet", "no player_input", "no position"};
    static uint64_t dernier[5];
    static unsigned n[5];
    if (!g_trace) return;
    const uint64_t t = maintenant_ms();
    if (n[raison]++, t - dernier[raison] < 2000) return;
    api->log("check ship %d: left alone, %s (%u times)", genre, dits[raison], n[raison]);
    dernier[raison] = t, n[raison] = 0;
}
// (essais) Un joueur, quand personne ne tient la manette : il pousse le stick vers la cible, à fond de loin et moins de près,
// avec 180 ms de retard et un pouce qui n'est pas instantané.
static void joueur_d_essai(const Vise *s, int vise, V3 pos, float xy[2]) {
    static float vu[11][2], pouce[2];
    static unsigned k;
    float *q = vu[k++ % 11];
    for (int i = 0; i < 2; i++) xy[i] = pouce[i] += 0.12f * (q[i] - pouce[i]);
    const V3 d = moins(s->v.p, pos);
    q[0] = vise ? -replier(lacet_de(d) - lacet_de(s->axe)) : 0, q[1] = vise ? -(tangage_de(d) - tangage_de(s->axe)) : 0;
    const float err = sqrtf(q[0] * q[0] + q[1] * q[1]), cran = err > 12 ? 1 : err > 5 ? 0.6f : err > 2 ? 0.3f : 0.15f;
    for (int i = 0; i < 2; i++) q[i] = err > 0.01f && err < 1000 ? q[i] / err * cran : 0;
}
static void avant_vol(SarCpu *c, uint64_t vm, uint64_t moi, int genre) {
    static Suivi suivi;
    static Aide aide;
    uint64_t fiche = 0;
    const uint64_t etat = objet_lie(c, vm, moi, 0xa0, &fiche);
    if (!etat || fiche != atomic_load(&g_etat_joueur)) {   // pas le vaisseau du joueur
        laisse(genre, !etat ? 0 : atomic_load(&g_etat_joueur) ? 1 : 2);
        return;
    }
    Valeur commandes, v;
    const uint64_t entree = lien(c, vm, moi, 0xd0, &commandes) ? objet_du(&commandes) : 0;
    if (!entree) {
        laisse(genre, 3);
        return;
    }
    static uint64_t lequel;
    static int32_t lequel_gen;
    static float bouclier;   // (essais) ce qu'il en restait
    static float caisse;     // 0 à 1 : ce que la caisse du Landmaster reçoit de ce que sa tourelle, elle, a toujours
    if (lequel != fiche || lequel_gen != lire_i(fiche + 0x40))   // un autre vaisseau n'hérite de rien
        lequel = fiche, lequel_gen = lire_i(fiche + 0x40), suivi = (Suivi){0}, aide = (Aide){0}, bouclier = caisse = 0;
    const int arwing = genre == ARWING;   // au-delà de +0x1cb, l'état de chaque véhicule a ses propres champs
    const uint64_t ns = maintenant_ns();
    Vaisseau w = {.ns = ns, .genre = genre, .libre = arwing && lire_i(etat + 0x1cc) == 1, .pos = lire_v(moi + 0x1cc),
                  .rail = vers(lire_f(etat + 0x1b0), lire_f(etat + 0x1ac)), .milieu = lire_v(etat + 0x190)};
    w.fige = arwing && ((lire_o(etat + 0x209) | lire_o(etat + 0x20a)) & 1);   // demi-tour, looping
    if (!fini(w.pos)) {
        laisse(genre, 4);
        return;
    }
    PUBLIER(g_vaisseau, w);
    atomic_store(&g_entite, entite_de(lire64(moi + 8)));

    Vise s;
    LIRE(s, g_vise);
    const int vise = s.v.actif && s.pilote && frais(ns, s.ns) && reglage(R_VERROU);
    prevenir_le_jeu(c, vm, moi, genre, etat, vise && !s.seul ? &s.v : NULL);

    float pas;
    moteur(c, F_TEMPS, vm, NULL, &v);
    memcpy(&pas, v.o, sizeof pas);
    const int souris = lire_i(entree + 0x44) == 2 || lire_i(entree + 0x44) == 3;
    const uint64_t boucliers = objet_lie(c, vm, moi, 0xe8, NULL);
    const int recul = boucliers && lire_o(boucliers + 0x45) & 1;   // rejeté par un choc
    float stick[2];
    // Pourquoi le vaisseau n'est pas à suivre en ce moment ; NULL : il l'est
    const char *refus = !(pas > 0) ? "time stopped" : lire_i(etat + 0x38) != 3 || lire_o(etat + 0xdf) & 1 ? "not flying"
        : lire_i(etat + 0x44) ? "stunned" : recul ? "knocked back" : lire_o(etat + 0xdb) & 1 ? "warping" : w.fige ? "loop or U-turn"
        : arwing && ((lire_o(etat + 0x20f) | lire_o(etat + 0x210)) & 1) ? "warping"
        : lire_i(etat + 0x7c) == 1 ? "cockpit view"   // la vue intérieure filtre et tourne le stick à sa façon
        : souris ? "mouse" : !lire_stick(c, vm, &commandes, stick) ? "no stick" : NULL;
    if (refus) stick[0] = stick[1] = 0;
    else if (g_joueur) joueur_d_essai(&s, vise, w.pos, stick);
    // La cible perdue, il finit d'écarter le vaisseau de ce qui est devant (voir viser).
    const int finit = (!s.v.actif || s.seul) && s.voie.detour && s.pilote && frais(ns, s.ns) && reglage(R_VERROU);
    // Le vaisseau suit une copie de ce stick (-60 à 60) : c'est elle que l'on remplace.
    Vol e = {.genre = genre, .libre = w.libre, .pos = w.pos, .axe = s.axe, .tangage = lire_f(moi + 0x1ac), .lacet = lire_f(moi + 0x1b0),
             .rail_tangage = lire_f(etat + 0x1ac), .rail_lacet = lire_f(etat + 0x1b0), .sans = finit, .jx = borne(stick[0] * 60, -60, 60),
             .jy = borne(stick[1] * 60, -60, 60)};
    // Vers un mur ou une mine, ni aide ni suivi : le joueur le mène seul (le suivi passe à côté, si c'est libre). La tourelle
    // du Landmaster, elle, peut toujours viser.
    const int detour = vise || finit ? s.voie.detour : 0, barre = !detour && (s.voie.barre || s.v.cachee >= 6);
    const int voulu = SUIVRE != SANS && !refus && (finit || (vise && !s.seul && (!s.v.perdu || detour) && (!barre || genre == LANDMASTER)));
    V3 ou = vise ? interception(w.pos, s.v.p, s.v.v, LASER_VITESSE, LASER_BOITE) : w.pos;
    if (detour) ou = plus(w.pos, fois(s.voie.sens, 5000));   // loin : de près, le suivi s'efface, un détour non
    else if (vise) ou = plus(ou, s.voie.ecart);   // un peu à côté : chercher_voie l'a vérifié
    if (barre) suivi.ax = suivi.ay = 0;           // rien ne convient : ne pas finir le geste, le joueur mène seul
    const float force = (float)reglage(R_SUIVI) / 100.0f;   // un détour, lui, se fait en entier
    float xy[2] = {0};
    int suit = refus ? 0 : SUIVRE == AIDE ? aider(&aide, &e, voulu, ou, force, &xy[0], &xy[1])
                     : suivre(&suivi, &e, voulu, ou, detour && force > 0 ? fmaxf(force, 0.6f) : force, &xy[0], &xy[1]);
    if (refus) suivi = (Suivi){0}, aide = (Aide){0}, caisse = 0;
    else if (g_joueur && !suit) xy[0] = e.jx, xy[1] = e.jy, suit = 1;
    caisse += borne((float)!barre - caisse, -0.125f, 0.125f);
    if (suit) {   // vers un mur, la caisse du Landmaster redevient au joueur, sans à-coup
        const float part = genre == LANDMASTER ? caisse : 1, corps[2] = {e.jx + part * (xy[0] - e.jx), e.jy + part * (xy[1] - e.jy)};
        const Valeur ajuste = valeur(5, corps, sizeof corps);
        ecrire(c, vm, &commandes, P_STICK_AJUSTE, &ajuste);
    }
    if (genre == LANDMASTER) {
        prendre();
        g_tourelle.ns = suit ? ns : 0, g_tourelle.x = xy[0] / 60, g_tourelle.y = xy[1] / 60, g_tourelle.entree = commandes;
        rendre();
    }
    atomic_store(&g_a_rendre, g_mise.rec || suivi.poids > 0 || aide.dx != 0 || aide.dy != 0);
    if (g_trace) {
        static uint64_t dernier;
        static int etapes, ecarts;
        static const char *refus_avant = "";
        const float brut[2] = {lire_f(entree + 0x118), lire_f(entree + 0x11c)};
        etapes++, ecarts += !refus && memcmp(brut, stick, sizeof brut);
        const float reste = lire_f(etat + 0xac);
        if (reste < bouclier - 5 && bouclier - reste < 1000) dire_choc(c, vm, objet_lie(c, vm, moi, 0x100, NULL), w.pos, bouclier, reste);
        bouclier = reste;
        if (refus != refus_avant) api->log("check steering: %s", refus ? refus : "allowed");
        refus_avant = refus;
        if (ns - dernier > 500000000u) {
            // ce que le vaisseau va lire, l'axe du réticule, l'écart de la cible, la cible du jeu (target_lock) et la vitesse du moteur
            float lu[2] = {0};
            propriete(c, vm, &commandes, P_STICK_AJUSTE, &v);
            if (v.o[16] == 5) memcpy(lu, v.o, sizeof lu);
            const V3 la = moins(s.v.p, w.pos), m = moins(w.pos, w.milieu), cote = unitaire(vectoriel(w.rail, v3(0, 0, 1)));
            const uint64_t app = atomic_load(&g_app);
            api->log("ship %d at (%.0f, %.0f, %.0f), %s, turned (%.1f, %.1f) from the path (%.1f, %.1f), stick (%.0f, %.0f) -> (%.0f, %.0f) %s, charge %.2f, "
                     "%d steps, %d stick copies, view %d, speed %.2f engine %.2f, reads (%.0f, %.0f), axis (%.1f, %.1f), target %.0f away %.1f off (%.1f, %.1f), game lock %llx, shield %.0f of %.0f, in its lane (%.0f, %.0f, %.0f)",
                     genre, w.pos.x, w.pos.y, w.pos.z, w.libre ? "open area" : "rails", e.tangage, e.lacet, e.rail_tangage, e.rail_lacet, e.jx, e.jy,
                     xy[0], xy[1], detour && suit ? "going around" : suit && (xy[0] != e.jx || xy[1] != e.jy) ? SUIVRE == AIDE ? "helping" : "following" : voulu ? "wanted" : vise && barre ? "blocked" : "own", lire_f(etat + 0xc4), etapes, ecarts, lire_i(etat + 0x7c),
                     atomic_load(&g_facteur) / 1000.0, app ? lire_f(app + 0x148c) : 0, lu[0], lu[1], norme(s.axe) > 0.5f ? tangage_de(s.axe) : 0,
                     norme(s.axe) > 0.5f ? lacet_de(s.axe) : 0, vise ? s.v.dist : 0, vise ? s.v.angle : -1, vise ? tangage_de(la) : 0, vise ? lacet_de(la) : 0,
                     (unsigned long long)(lire_o(etat + 0xf8) == 0x12 ? lire64(etat + 0xe8) : 0), lire_f(etat + 0xac), lire_f(etat + 0xa8),
                     scalaire(m, w.rail), scalaire(m, cote), scalaire(m, vectoriel(cote, w.rail)));
            dernier = ns, etapes = ecarts = 0;
        }
    }
}
static int film_fige(SarCpu *c, uint64_t vm, uint64_t moi);   // film.h : un film le tient-il ?
static void film_tir(const Vise *s, V3 de, float portee);
static int film_tient(uint64_t ns);
static float film_apres(uint64_t ns);
static float film_vitesse(uint64_t ns, float dt, float ecrit, float f, float choisie);
static int cockpit_suivi(void);   // cockpit.h : ce que montre la vue intérieure, et où
static int cockpit_dedans(SarCpu *c, uint64_t vm, uint64_t moi);
static void cockpit_place(SarCpu *c, uint64_t vm, uint64_t moi, int dedans);
static void vrille_passer(SarCpu *c, uint64_t vm, uint64_t moi);   // vrille.h : les chasseurs qui tombent, une aile en moins
// Le vaisseau va lire ses commandes, tourner, avancer et tirer (late_tick de chaque véhicule).
static void sur_vol(SarCpu *c) {
    const int genre = c->pc == fonction(F_VOL_LANDMASTER) ? LANDMASTER : c->pc == fonction(F_VOL_SOUSMARIN) ? BLUE_MARINE : ARWING;
    uint64_t vm, garde[31];
    const uint64_t moi = instance(c->x[0], &vm);
    memcpy(garde, c->x, sizeof garde);
    if (moi) vrille_passer(c, vm, moi);   // vrille : avant tout, un film ne les arrête pas de tomber
    if (moi && genre == ARWING && film_fige(c, vm, moi)) {   // film : cette étape n'a pas lieu pour lui, et rien n'en bouge
        memcpy(c->x, garde, sizeof garde);
        if (c->x[8]) memset(sar_guest_ptr(c->x[8]), 0, sizeof(Valeur));   // un gestionnaire rend une valeur vide
        return;
    }
    const int cockpit = moi && genre == ARWING && cockpit_suivi();
    if (moi && (reglage(R_VERROU) || cockpit || atomic_load(&g_a_rendre))) avant_vol(c, vm, moi, genre);
    const int dedans = cockpit && cockpit_dedans(c, vm, moi);
    memcpy(c->x, garde, sizeof garde);
    api->call_original(c);
    if (!cockpit) return;
    memcpy(garde, c->x, sizeof garde);
    cockpit_place(c, vm, moi, dedans);
    memcpy(c->x, garde, sizeof garde);
}
// La tourelle du Landmaster lit le stick lui-même, pas sa copie ajustée. Il est aussi la mémoire du lissage : rendu après.
static void sur_tourelle(SarCpu *c) {
    uint64_t vm, garde[31];
    Valeur entree;
    float voulu[2], avant[2];
    const uint64_t moi = instance(c->x[0], &vm);
    prendre();
    const uint64_t quand = g_tourelle.ns;
    entree = g_tourelle.entree, voulu[0] = g_tourelle.x, voulu[1] = g_tourelle.y;
    rendre();
    memcpy(garde, c->x, sizeof garde);
    const int suit = moi && frais(maintenant_ns(), quand) && objet_du(&entree) && lire_stick(c, vm, &entree, avant);
    Valeur v = valeur(5, voulu, sizeof voulu);
    if (suit) ecrire(c, vm, &entree, P_STICK, &v);
    memcpy(c->x, garde, sizeof garde);
    api->call_original(c);
    if (!suit) return;
    memcpy(garde, c->x, sizeof garde);
    v = valeur(5, avant, sizeof avant);
    ecrire(c, vm, &entree, P_STICK, &v);
    memcpy(c->x, garde, sizeof garde);
}

// ---------------------------------------------------------------------------------------------------------------- les tirs

enum { T_LASER, T_CHARGE, T_BOMBE };

// L'arme est-elle celle du joueur ? Elle nomme l'entité qui la porte (+0x70). À défaut, ce qui n'a pas d'autre maître et
// tire d'où il est : ses équipiers, eux aussi, tirent peut-être par ici.
static int du_joueur(SarCpu *c, uint64_t vm, uint64_t arme, V3 p, const Vaisseau *w) {
    Valeur porteur, qui, v;
    V3 la;
    uint64_t lui = 0;
    memcpy(&porteur, sar_guest_ptr(arme + 0x70), sizeof porteur);
    if (porteur.o[16] == 0x13 && resoudre(c, vm, arme, &porteur)) memcpy(&lui, porteur.o, sizeof lui);
    moteur(c, F_PROPRIETAIRE, vm, NULL, &qui);
    const int maitre = qui.o[16] == 0x10 && (qui.o[8] | qui.o[9]);
    int local = 0;
    if (maitre) moteur(c, F_LOCAL, vm, &qui, &v), local = v.o[0] & 1;
    const uint64_t sien = atomic_load(&g_entite);
    if (g_trace) {
        static int dites;
        if (dites < 60) dites++, api->log("check weapon: carried by %llx (the ship is %llx), owner %d local %d, %.0f from the ship",
                                          (unsigned long long)lui, (unsigned long long)sien, maitre, local, norme(moins(p, w->pos)));
    }
    if (lui && lui == sien) return 1;
    if (maitre) return local && norme(moins(p, w->pos)) < 600;
    if (lui && position(c, vm, lui, &la) && norme(moins(la, w->pos)) > 60) return 0;
    return norme(moins(p, w->pos)) < 300;
}
// La vitesse moyenne d'un tir chargé sans cible, sur cette distance : il part à 1800, gagne 11700 par seconde, jusqu'à 6000.
static float vitesse_charge(float d) {
    const float t = d < 1400 ? (sqrtf(1800.0f * 1800.0f + 23400.0f * d) - 1800.0f) / 11700.0f : 0.359f + (d - 1400) / 6000.0f;
    return t > 0.01f ? d / t : 1800;
}

// Ce que vaut chaque tir : sa vitesse, jusqu'où il va
static float vitesse_tir(int genre, const Vaisseau *w, float d) {
    return genre == T_LASER ? LASER_VITESSE : genre == T_CHARGE ? vitesse_charge(d) : w->genre == BLUE_MARINE ? 2100.0f : 4200.0f;
}
static float portee_tir(int genre, const Vaisseau *w) {
    return genre == T_LASER ? portee_laser(w) : genre == T_CHARGE ? 5200.0f : w->genre == BLUE_MARINE ? 2100.0f : 4700.0f;
}

// args : la cible, d'où, vers où (quaternion), l'avance en ms. Rend NULL s'ils ont changé, sinon pourquoi pas.
static const char *incliner(SarCpu *c, uint64_t vm, uint64_t arme, int genre, Valeur args[4], const Vise *s, const Vaisseau *w, float *angle) {
    const uint64_t ns = maintenant_ns();
    if (!s->v.actif || !s->pilote) return "no target";
    if (s->v.perdu) return "target gone";
    if (s->v.cachee) return "target hidden";
    if (!frais(ns, s->ns) || !frais(ns, w->ns)) return "old target";
    if (s->seul && genre != T_LASER) return "locked by itself";
    V3 p;
    Q4 q;
    if (args[1].o[16] != 6 || args[2].o[16] != 7) return "unknown arguments";
    memcpy(&p, args[1].o, sizeof p), memcpy(&q, args[2].o, sizeof q);
    if (!fini(p)) return "nowhere";
    if (!du_joueur(c, vm, arme, p, w)) return "not the player's";

    if (genre != T_LASER && (s->v.cle.partie < 0 || zone(s->v.cle))) {   // le jeu sait mener un tir chargé ou une bombe jusqu'à un ennemi
        args[0] = valeur_cible(&s->v);
        return NULL;
    }
    float max = (float)reglage(R_FLECHIR);
    if (max <= 0) return "bending off";
    const V3 ou = interception(p, s->v.p, s->v.v, vitesse_tir(genre, w, norme(moins(s->v.p, p))), genre == T_LASER ? LASER_BOITE : 0);
    if (norme(moins(ou, p)) - s->v.rayon >= portee_tir(genre, w)) return "out of reach";
    max = genre != T_LASER ? 10 + max : s->seul && max > 8 ? 8 : max;
    if (!flechir(&q, p, ou, max, angle)) return "too far aside";
    args[2] = valeur(7, &q, sizeof q);
    if (genre != T_LASER) args[0] = valeur_cible(NULL);   // sinon il virerait vers le milieu du boss
    return NULL;
}
static void sur_tir(SarCpu *c) {
    const int genre = c->pc == fonction(F_TIR_CHARGE) ? T_CHARGE : c->pc == fonction(F_BOMBE) ? T_BOMBE : T_LASER;
    uint64_t vm, garde[31];
    const uint64_t moi = instance(c->x[0], &vm);
    Valeur args[4];
    const char *refus = "off";
    if (moi && c->x[1] && reglage(R_VERROU)) {
        Vise s;
        Vaisseau w;
        float angle = -1;
        const uint32_t ou = (uint32_t)(c->pc - g_main);
        memcpy(garde, c->x, sizeof garde);
        memcpy(args, sar_guest_ptr(c->x[1]), sizeof args);
        LIRE(s, g_vise);
        LIRE(w, g_vaisseau);
        refus = incliner(c, vm, moi, genre, args, &s, &w, &angle);
        if (!refus && genre == T_LASER && w.genre == ARWING) {   // film : sera-ce le dernier ?
            V3 de;
            memcpy(&de, args[1].o, sizeof de);
            film_tir(&s, de, portee_laser(&w));
        }
        if (g_trace) {
            V3 p;
            memcpy(&p, args[1].o, sizeof p);
            static int dites[3];
            if (dites[genre] < 20) dites[genre]++, api->log("check shot: %x, ship %d, kinds %x %x %x %x", ou, w.genre, args[0].o[16], args[1].o[16], args[2].o[16], args[3].o[16]);
            api->log("shot %d from (%.0f, %.0f, %.0f): %s, %.1f degrees off, target %.0f away", genre, p.x, p.y, p.z, refus ? refus : "aimed", angle, s.v.dist);
        }
        memcpy(c->x, garde, sizeof garde);
    }
    if (!refus) c->x[1] = (uint64_t)(uintptr_t)args;
    api->call_original(c);
}

// -------------------------------------------------------------------------------------------------------------- le ralenti

static const float kDurees[] = {2, 3, 4, 6, 8, 12, 0};   // secondes ; 0 : sans fin
static const float kRecharges[] = {36, 20, 10};          // secondes pour remplir une réserve vide

// La variable du moteur « sim.speed_factor » : le jeu fait moins d'étapes par seconde, toutes pareilles. Tout ralentit
// ensemble, sauf le son. Jamais 0 : le moteur divise par elle.
static int regler_vitesse(SarCpu *c, uint64_t app, float f) {
    const uint64_t variables = lire64(app + 0xa20);
    if (!bonne(variables) || !(f >= 0.1f && f <= 1.0f)) return 0;
    uint64_t garde[31];
    float v0[4], q[4] = {f};
    memcpy(garde, c->x, sizeof garde);
    api->vreg_get(c, 0, v0), api->vreg_set(c, 0, q);
    api->call(c, fonction(F_VARIABLE), 2, variables, g_main + VARIABLE_VITESSE);
    api->vreg_set(c, 0, v0);
    memcpy(c->x, garde, sizeof garde);
    return 1;
}
static void sur_presentation(SarCpu *c, uint64_t image, void *user) {
    (void)image, (void)user;
    static Ralenti r = {.f = 1, .reserve = 1};
    static float ecrit = 1;
    static uint64_t avant, change;
    static int appuis_avant, refuse, permis_avant, tenu_avant;
    const uint64_t ns = maintenant_ns();
    const float dt = avant ? (float)(ns - avant) * 1e-9f : 0;
    avant = ns;
    const int appuis = atomic_load(&g_ralenti_appuis), mode = reglage(R_RALENTI), tenu = atomic_load(&g_ralenti_tenu);
    const int appui = appuis != appuis_avant || (mode == 2 && tenu && !tenu_avant);   // ou déjà tenu quand le vol commence
    appuis_avant = appuis, tenu_avant = tenu;
    const float gain = 0.02f * (float)atomic_exchange(&g_touches, 0) + 0.10f * (float)atomic_exchange(&g_abattus, 0);
    const uint64_t app = atomic_load(&g_app);
    static uint64_t app_dit = 1;
    if (g_trace && (app_dit != app || (appui && !app)))
        api->log("check slow motion: engine %llx, its variables %s, speed there %.2f", (unsigned long long)app, app && bonne(lire64(app + 0xa20)) ? "found" : "not found",
                 app ? lire_f(app + 0x148c) : 0);
    app_dit = app;
    if (!app || (!mode && ecrit == 1 && r.f == 1 && !film_tient(ns))) {
        r = (Ralenti){.f = r.f, .reserve = 1};
        return;
    }
    // Une pause ou une cinématique se voit à g_pilote ; le délai ne sert qu'aux chargements, où plus aucun script ne passe. Il
    // laisse passer un à-coup du jeu, dont une étape dure déjà jusqu'à 83 ms.
    // Pendant un film, le ralenti attend tel quel, sans rien dépenser ; juste après, il est encore permis le temps que le joueur soit revu.
    const uint64_t t = ns / 1000000u;
    const int film = film_tient(ns);
    const float apres = film ? -1 : film_apres(ns);
    const int vole = mode && atomic_load(&g_pilote) && !a_plusieurs(t), permis = !a_plusieurs(t) && (film || (vole && age(t, &g_pilote_ms) < 600) || (mode && apres >= 0 && apres < 0.35f));
    int demande = D_RIEN;
    if (film) demande = D_RIEN;
    else if (appui) demande = mode == 1 && r.actif ? D_SORTIR : D_ENTRER;
    else if (mode == 2 && !tenu) demande = D_SORTIR;
    else if (mode == 2 && permis && !permis_avant) demande = D_ENTRER;   // bouton gardé pendant une pause
    if (g_trace && vole && !permis && permis_avant) api->log("check slow motion: no step of the game for %d ms", (int)age(t, &g_pilote_ms));
    permis_avant = permis;
    const ReglageRalenti k = {borne((float)reglage(R_VITESSE), 20, 80) / 100.0f, kDurees[reglage(R_DUREE)], kRecharges[reglage(R_RECHARGE)]};
    const int fait = ralenti_avancer(&r, &k, film || (r.actif && apres >= 0 && apres < 0.8f) ? 0 : dt, permis, demande, gain);
    if (permis && demande == D_ENTRER && !r.actif) refuse = 1, change = ns;   // réserve vide
    if (fait) refuse = 0, change = ns;
    if (fait > 0) sonner(SON_RALENTIR);
    if (fait < 0 && permis) sonner(SON_REPRENDRE);
    const float f = permis ? film_vitesse(ns, dt, ecrit, r.f, k.vitesse) : r.f;
    if (f != ecrit && regler_vitesse(c, app, f)) ecrit = f;
    atomic_store(&g_facteur, (int)(ecrit * 1000 + 0.5f));
    const Montre m = {.f = r.f, .reserve = r.reserve, .actif = r.actif, .sans_fin = k.duree <= 0, .refuse = refuse, .change = change};
    PUBLIER(g_montre, m);
    if (hud && (film || r.actif || r.f < 1 || r.reserve < 0.999f || ns - change < 1500000000u)) hud->show(200);
    if (g_trace && (fait || (permis && demande == D_ENTRER)))
        api->log("slow motion %s: %.2f, reserve %.2f", fait > 0 ? "starts" : fait < 0 ? "ends" : "refused or on", r.f, r.reserve);
}
// Les effets (explosions, traînées) avancent du temps réel : on leur donne celui du jeu. Appelée par des appels directs : il
// faut la ligne de hooks.txt et une reconstruction ; sans elle, ils gardent leur vitesse.
static void sur_effets(SarCpu *c) {
    const uint64_t app = atomic_load(&g_app);
    if (app && lire_f(app + 0x148c) < 0.999f) {
        const float q[4] = {lire_f(app + 0x147c) * lire_f(app + 0x1484)};
        if (q[0] > 0.001f && q[0] < 0.1f) api->vreg_set(c, 0, q);
    }
    api->call_original(c);
}

// --------------------------------------------------------------------------------------------------------------- à l'écran

// Quatre équerres autour de (x, y) ; r : demi-côté, l : longueur des branches
static void equerres(Toile *t, float x, float y, float r, float l, float ep, uint32_t col, uint32_t ombre) {
    for (int passe = 0; passe < 2; passe++) {
        const float e = passe ? ep : ep * 1.9f;
        const uint32_t q = passe ? col : ombre;
        for (int i = 0; i < 4; i++) {
            const float sx = i & 1 ? 1.0f : -1.0f, sy = i & 2 ? 1.0f : -1.0f;
            trait(t, x + sx * (r + e * 0.5f), y + sy * r, x + sx * (r - l), y + sy * r, e, q);
            trait(t, x + sx * r, y + sy * (r - e * 0.5f), x + sx * r, y + sy * (r - l), e, q);
        }
    }
}
static void jauge(Toile *t, float x, float y, float l, float h, float k, uint32_t col, uint32_t fond) {
    trait(t, x - l * 0.5f - h * 0.3f, y, x + l * 0.5f + h * 0.3f, y, h * 1.6f, fond);
    if (k > 0) trait(t, x - l * 0.5f, y, x - l * 0.5f + l * borne(k, 0, 1), y, h, col);
}

// (rx, ry) : le réticule, ou le milieu de l'image
static void dessiner_cible(const SarHudCanvas *c, Toile *t, const Vise *s, float rx, float ry, uint64_t ns) {
    static uint32_t qui;
    static uint64_t depuis;
    const float u = c->scale;
    if (s->cherche && !s->seul) {   // rien à verrouiller : bien visible une seconde, puis à peine
        const float a = 1 - 0.7f * borne(((float)(ns - s->depuis) * 1e-9f - 1) / 0.4f, 0, 1);
        equerres(t, rx, ry, 38 * u, 9 * u, 2 * u, couleur(0xFFFFFFu, 0.40f * a), couleur(0, 0.18f * a));
    }
    if (!s->v.actif) {
        qui = 0;
        return;
    }
    const Endroit e = suite_lire(&s->cible, ns);
    if (e.qui != qui) qui = e.qui, depuis = ns;
    const float ms = (float)(ns - depuis) * 1e-6f, k = borne(ms / 150, 0, 1), alpha = s->seul ? 0.75f : 1;
    // orange : un tir l'atteindrait ; jaune : trop loin, trop de côté, ou seulement une bombe ; gris : rien ne la blesse là
    const uint32_t ton = s->v.ferme ? 0xC8BEB4u : s->atteint ? 0x2A6CFFu : 0x3CE6FFu;
    const uint32_t col = couleur(melange(0xFFFFFFu, ton, s->seul ? 1 : borne(ms / 220, 0.2f, 1)), alpha * (s->v.ferme ? 0.6f : 1)), ombre = couleur(0, alpha * 0.40f);
    if (e.dedans) {
        const float x = e.x * c->width, y = e.y * c->height;
        const float r = borne(e.r * c->height, 30 * u, 170 * u) * (s->seul ? 1 : 1 + 0.9f * (1 - k) * (1 - k));
        equerres(t, x, y, r, borne(r * 0.42f, 7 * u, 30 * u), (s->seul ? 2.6f : 4.0f) * u, col, ombre);
        if (s->v.cle.partie >= 0) {   // le point visé d'une partie
            const float d = 5 * u, losange[8] = {x, y - d, x + d, y, x, y + d, x - d, y};
            t->convexe(t, losange, 4, col);
        }
        if (s->v.actif && s->vie > 0)
            jauge(t, x, y + r + 13 * u, borne(2 * r, 44 * u, 150 * u), 4 * u, s->vie, col, couleur(0, alpha * 0.5f));
    } else if (!s->seul) {   // hors de l'image : une flèche autour du réticule
        const float ax = e.ax, ay = e.ay, x = rx + ax * 104 * u, y = ry + ay * 104 * u, l = 20 * u, d = 13 * u;
        for (int passe = 0; passe < 2; passe++) {
            const float g = passe ? 0 : 3 * u;
            const float f[8] = {x + ax * (l + 1.6f * g), y + ay * (l + 1.6f * g), x - ay * (d + g) - ax * g, y + ax * (d + g) - ay * g,
                                x + ax * (l * 0.28f - g), y + ay * (l * 0.28f - g), x + ay * (d + g) - ax * g, y - ax * (d + g) - ay * g};
            // deux triangles : la flèche est creuse à l'arrière
            const float a[6] = {f[0], f[1], f[2], f[3], f[4], f[5]}, b[6] = {f[0], f[1], f[4], f[5], f[6], f[7]};
            t->convexe(t, a, 3, passe ? col : ombre), t->convexe(t, b, 3, passe ? col : ombre);
        }
    }
}

static void dessiner_ralenti(const SarHudCanvas *c, Toile *t, const Montre *m, float rx, float ry, uint64_t ns) {
    const float u = c->scale, W = c->width, H = c->height, force = borne((1 - m->f) / 0.35f, 0, 1);
    if (force > 0.01f) {   // les bords de l'image s'assombrissent, en bleu : beaucoup de cadres très légers l'un dans l'autre, et les coins
        const uint32_t q = couleur(0x3A1E08u, 0.024f * force);
        for (int i = 1; i <= 20; i++) {
            const float k = (float)i / 20, e = 0.15f * k * k * H, l = e * 1.6f, g = 2.6f * l;
            const float bords[8][8] = {{0, 0, W, 0, W, e, 0, e}, {0, H - e, W, H - e, W, H, 0, H},
                                       {0, e, l, e, l, H - e, 0, H - e}, {W - l, e, W, e, W, H - e, W - l, H - e},
                                       {0, 0, g, 0, 0, g}, {W, 0, W, g, W - g, 0}, {0, H, 0, H - g, g, H}, {W, H, W - g, H, W, H - g}};
            for (int j = 0; j < 8; j++) t->convexe(t, bords[j], j < 4 ? 4 : 3, q);
        }
    }
    const float passe = m->change ? (float)(ns - m->change) * 1e-9f : 1e9f;
    const float alpha = m->actif ? 1 : fmaxf(borne((1.5f - passe) / 0.5f, 0, 1), m->reserve < 0.999f ? 0.5f : 0);   // elle reste tant qu'elle se remplit
    if (alpha <= 0 || (m->sans_fin && !m->actif)) return;
    // la réserve : un arc à gauche du réticule, qui se vide vers le bas
    enum { N = 18 };
    const float r = 74 * u, a0 = 2.44f, a1 = 3.84f;   // radians, y vers le bas : du bas à gauche au haut à gauche
    const int bas = m->refuse || m->reserve < 0.25f;
    const float clignote = m->refuse && passe < 0.6f ? 0.5f + 0.5f * cosf(passe * 31.4f) : 1;
    const uint32_t plein = couleur(bas ? 0x3C5AFFu : 0xFFDC78u, alpha * clignote), vide = couleur(0, alpha * 0.45f);
    for (int i = 0; i < N; i++) {
        const float x0 = a0 + (a1 - a0) * (float)i / N, x1 = a0 + (a1 - a0) * (float)(i + 1) / N;
        trait(t, rx + r * cosf(x0), ry + r * sinf(x0), rx + r * cosf(x1), ry + r * sinf(x1), 8 * u, vide);
    }
    for (int i = 0; i < N; i++) {
        const float k0 = (float)i / N, k1 = fminf((float)(i + 1) / N, m->sans_fin ? 1 : m->reserve);
        if (k1 <= k0) break;
        const float x0 = a0 + (a1 - a0) * k0, x1 = a0 + (a1 - a0) * k1;
        trait(t, rx + r * cosf(x0), ry + r * sinf(x0), rx + r * cosf(x1), ry + r * sinf(x1), 4.5f * u, plein);
    }
}
#endif
