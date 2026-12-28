// film.h : le film d'un ennemi abattu au ralenti. Une autre caméra le montre, plus lentement encore, pendant que le vaisseau du
// joueur attend, intouchable ; puis le jeu reprend où il en était, en douceur. Inclus une fois, par starfox_extras.c, en dernier.
//
// Deux façons de commencer : le tir qui part maintenant va l'abattre (ce qu'il lui reste de vie, moins les tirs déjà en route), et le
// film suit ce tir ; ou l'ennemi vient de mourir (tir chargé, bombe, tir sans verrou), et il ne montre que la fin.
//
// Rien de la caméra du jeu n'est changé : pendant sa phase de dessin, une deuxième vue est donnée au moteur, avec une priorité plus
// haute. Dès que l'on n'en donne plus, celle du jeu est de nouveau là. Le vaisseau attend parce que son étape (late_tick : trajet,
// commandes, tirs, bouclier, caméra) n'a pas lieu : il la reprend sans que rien n'y ait bougé.
//
// Six moments, chacun sur le fil qui l'appelle :
//   - film_tir(), à la naissance d'un tir (combat.h) : sera-t-il le dernier ?
//   - film_etape(), à chaque passage du réticule, avant la visée : commence, mène et finit le film, prend et rend ce qui est au jeu ;
//   - sur_projectile(), à chaque étape de chaque tir : celui que l'on suit ne manque pas ;
//   - film_fige(), avant l'étape du vaisseau : a-t-elle lieu ?
//   - film_filmer(), quand la caméra du jeu se dessine : la nôtre ;
//   - film_vitesse(), film_dessiner(), à chaque image : la vitesse du jeu, pendant et juste après ; les bandes, l'éclat.
// Si le réticule ne passe plus (chargement, erreur), les autres le voient à la date de la dernière étape, et tout reprend.
#ifndef FILM_H
#define FILM_H
#include "prises.h"

#define TYPE_JAUGES 0x380ac57eu     // hud_root_controller
#define NOM_JAUGES 0xc07fd4b        // « hud_root_controller.vscript »
#define TYPE_FLOU 0x48c8c0e5u       // arwing_custom_radial_blur : il sait quel œil est celui du joueur
#define NOM_FLOU 0xc0c0e5c          // « arwing_custom_radial_blur.vscript »
#define CACHER_JAUGES 0xc1b2ad0     // « handle_signal_hide_full_hud »
#define FILM_VIEUX 700000000ull     // ns sans étape : le film est fini, quoi qu'il en dise (au plus lent, une étape dure 167 ms)
#define FILM_MAX 9.0f               // secondes : jamais plus long
#define FILM_GRACE 0.8f             // secondes après le film, au plus vite au ralenti
#define FILM_MONTEE 1.0f            // et pour revenir à la vitesse normale
#define FILM_PROTEGE 60             // étapes (1 s de jeu) où rien ne touche encore le vaisseau, après
#define FILM_PORTEE 7000.0f         // un ennemi qui meurt plus loin ne vaut pas un film
#define PAS_LASER (LASER_VITESSE * ETAPE)

enum { FILM_RIEN, FILM_APPROCHE, FILM_IMPACT, FILM_RETOUR };
enum {   // (essais) RECOMP_EXTRAS_FILM, ou « film_without » : ce que l'on laisse de côté
    SANS_ARRET = 1, SANS_PROTECTION = 2, SANS_JAUGES = 4, SANS_FLOU = 8, SANS_ELAN = 16, SANS_DEHORS = 32, SANS_GUIDE = 64, SANS_RETICULE = 128
};
static _Atomic int g_film_sans;
static _Atomic int g_film_lentille = 40, g_film_flou = 12, g_film_elan = 12;   // la profondeur de champ (la lentille ; le flou), l'élan (centièmes) : à juger à l'écran
static int g_film_sur, g_film_flou_sur, g_film_tir_sur, g_effets_surs;        // les fonctions du jeu qu'il faut sont là ; les explosions ralentissent aussi

typedef struct {
    int phase;
    Prise prise;
    uint64_t etat;           // la fiche de l'état du vaisseau du joueur, et sa génération
    int32_t etat_gen;
    uint64_t camera;         // celle de la caméra du jeu dont on prend la place
    int dedans;              // il volait dans la vue du cockpit
    int masque;              // l'œil du joueur, pour les effets ; 0 : inconnu
    int32_t suite;           // change à chaque coupe : le moteur ne glisse pas d'une vue à l'autre
    Cle cle;                 // l'ennemi
    V3 cible, vitesse;       // où il est, la dernière fois qu'il a été vu
    float hauteur;           // où est son milieu, au-dessus de son origine
    float t, t0;             // secondes de film ; et quand cette prise a commencé
    float impact, parti;     // depuis qu'il est touché à mort, depuis qu'il n'est plus là ; négatif : pas encore
    float retour;            // depuis le début du retour
    int pas_retour;          // en étapes
    float duree, duree_retour;   // de l'approche, prévue ; du retour
    float etapes;            // que le tir met à le toucher
    V3 axe;                  // du tir
    int glisse;              // le retour : 1 d'un trait jusqu'à la caméra du jeu, 0 d'une coupe
    int arrive;              // étapes depuis qu'il y est
    int bouche;              // étapes de suite où quelque chose le cache
    uint32_t debut;          // l'étape où il a commencé
    uint64_t ns_impact;
} Film;
static Film g_film;          // sous g_mx ; écrit par film_etape seulement
static struct { V3 p; float recul; uint32_t etape, n; } g_film_vu;              // sous g_mx : d'où l'on a filmé en dernier, à quelle distance ; combien de fois
static struct { Cle cle; float ecart; } g_film_trait;                          // sous g_mx : le tir que l'on suit
static struct { uint64_t ns; Cle cle; V3 de, ou; float etapes; int devance; } g_film_demande;   // sous g_mx : un tir qui va abattre vient de partir ; devancé : d'autres sont en route devant lui
static struct { Cle cle; int vaut; } g_film_vise;                               // sous g_mx : l'ennemi verrouillé vaut un film
static atomic_int g_film_pret;              // à la dernière étape, un film pouvait commencer
static atomic_int g_film_f;                 // la vitesse demandée, en millièmes ; 0 : pas de film
static _Atomic uint64_t g_film_ns;          // sa dernière étape
static _Atomic uint64_t g_film_fini;        // quand le dernier s'est fini, de lui-même ; 0 : interrompu
static atomic_int g_film_passer, g_film_avale;   // le joueur veut le passer ; ses appuis nouveaux ne sont pas pour le jeu
static atomic_int g_film_approche;          // il suit un tir
static _Atomic uint64_t g_film_dehors;      // le vaisseau (jeton de son état) que l'on fait voir du dehors : sa caméra forcée (+0xdf) est à nous ; 0 : aucun

static int film_tient(uint64_t ns) {   // un film passe-t-il ?
    const uint64_t q = atomic_load(&g_film_ns);
    return atomic_load(&g_film_f) > 0 && q && (int64_t)(ns - q) < (int64_t)FILM_VIEUX;
}
static float film_longueur(void) {
    static const float k[] = {0.7f, 1, 1.35f};
    return k[reglage(R_FILM_LONG)];
}
static uint32_t film_hasard(void) {
    static _Atomic uint32_t g = 0x9E3779B9u;
    uint32_t x = atomic_fetch_add(&g, 0x6D2B79F5u) ^ (uint32_t)(maintenant_ns() >> 10);
    x = (x ^ x >> 15) * 0x2C1B3C6Du, x = (x ^ x >> 12) * 0x297A2D39u;
    return x ^ x >> 15;
}
static Cle entier_de(Cle k) { return (Cle){k.rec, k.gen, -1}; }

// ------------------------------------------------------------------------------------------------------- lesquels, et quand

// Un ennemi dont la mort se montre. Pas les boss, qui ont leurs propres scènes, ni ce qui n'est pas un ennemi, ni les missiles.
static int film_vaut(uint64_t o) {
    const int x = espece(lire64(o));
    if (x == X_LOUP) {
        const int p = lire_i(o + 0x344);
        return est_type(o, TYPE_LOUP) && p >= 4 && p <= 7 && !(lire_o(o + 0x51d) & 1) ? 2 : 0;   // 2 : un as de Star Wolf
    }
    if (x == X_KATINA) return lire_i(o + 0x368) != 1;
    if (x == X_PETIT) return fabsf(lire_f(o + 0xa0)) > 0.001f;
    if (x != X_MOTIF || lire_o(o + 0x496) & 1) return 0;
    const int genre = lire_i(o + 0x364);
    float malus = 0;
    return genre != 17 && genre != 30 && genre != 77 && motif_visable(genre, lire_f(o + 0xa0), &malus) && malus < 0.5f;
}
// Assez longtemps après le dernier ? (vaut : voir film_vaut)
static int film_assez(int vaut) {
    static const float kEcarts[] = {0, 14, 7, 2.5f};
    const uint64_t q = atomic_load(&g_film_ns);
    return !q || (float)(maintenant_ns() - q) * 1e-9f > (vaut == 2 ? 2.5f : kEcarts[reglage(R_FILM)]);
}
// Un tirage par ennemi, retenu : celui du tir qui va l'abattre vaut aussi pour sa mort. Rend 1 si ce sera un film.
static int film_tirage(Cle k, int vaut) {
    static struct { Cle cle; int oui; uint64_t ns; } sorts[24];   // sous g_mx
    static unsigned n;
    static int rates;             // de suite : la chance monte, « parfois » ne veut pas dire « jamais »
    static const int kChances[] = {0, 34, 65, 100};
    const uint64_t ns = maintenant_ns();
    const int de = (int)(film_hasard() % 100);
    int oui = -1;
    prendre();
    for (int i = 0; i < 24; i++)
        if (sorts[i].ns && ns - sorts[i].ns < 8000000000ull && meme_ennemi(sorts[i].cle, k)) oui = sorts[i].oui;
    if (oui < 0) {
        oui = vaut == 2 || de < kChances[reglage(R_FILM)] + 22 * rates;
        rates = oui ? 0 : rates + 1;
        const unsigned j = n++ % 24;
        sorts[j].cle = k, sorts[j].oui = oui, sorts[j].ns = ns;
    }
    rendre();
    return oui;
}

// Un laser du joueur vient de partir de `de` vers l'ennemi verrouillé, bien orienté : l'abattra-t-il ? Oui s'il y suffit à lui seul. Ceux
// qui sont en route ne comptent pas : dans le jeu, la moitié manquent une cible qui vire à 5000 de là, et le film suivait alors un tir
// que l'ennemi encaissait. Mais s'il y en a, l'un d'eux l'abattra peut-être avant lui : la caméra attend alors près de l'ennemi, au
// lieu de suivre un tir pour le quitter aussitôt. À bout de portée, rien n'est sûr non plus : le trait s'éteint d'un pas à l'autre
// (dans le jeu, un pas avant l'ennemi), et celui-ci ne vole pas droit ; l'épave se filmera si elle vient. Les deux traits d'une même
// salve, une fois. Toujours sur le fil du vaisseau du joueur. portee : celle de ses lasers, là où il est.
static void film_tir(const Vise *s, V3 de, float portee) {
    static struct { Cle cle; int degats; uint32_t parti, arrive; V3 de; } vols[24];
    static unsigned n;
    if (!atomic_load(&g_film_pret)) return;
    prendre();
    const int vaut = meme_ennemi(g_film_vise.cle, s->v.cle) ? g_film_vise.vaut : 0;
    rendre();
    const uint64_t o = objet_de(s->v.cle.rec, s->v.cle.gen), fiche = atomic_load(&g_etat_joueur), etat = bonne(fiche) ? objet_de(fiche, lire_i(fiche + 0x40)) : 0;
    if (!vaut || !o || !etat || lire_i(o + 0x3c) != 2) return;
    const int degats = lire_i(etat + 0x64) >= 2 ? 15 : 10;
    const int vie = lire_i(o + 0x348);
    int route = 0;
    for (int i = 0; i < 24; i++) {
        if (!vols[i].cle.rec || !meme_ennemi(vols[i].cle, s->v.cle)) continue;
        if (vols[i].parti == g_etape && norme(moins(vols[i].de, de)) < 250) return;
        if ((int32_t)(vols[i].arrive - g_etape) > 0) route += vols[i].degats;
    }
    const float d = norme(moins(s->v.p, de)), etapes = etapes_du_tir(d, s->v.rayon);
    const unsigned j = n++ % 24;
    vols[j].cle = s->v.cle, vols[j].degats = degats, vols[j].parti = g_etape, vols[j].arrive = g_etape + (uint32_t)ceilf(etapes) + 1, vols[j].de = de;
    if (vie <= 0 || vie > degats) return;
    if (vaut == 2 && (lire_i(o + 0x5c) == 10 || lire_i(o + 0x4bc) > 0)) return;   // en tonneau, ou sous son bouclier : rien ne le touche
    if (etapes < 3 || !film_assez(vaut)) return;                                   // de trop près, il n'y a rien à suivre : la fin seule
    const float atteint = norme(moins(interception(de, s->v.p, s->v.v, LASER_VITESSE, LASER_BOITE), de)) - s->v.rayon;
    const float sur = portee - PAS_LASER - fmaxf(PAS_LASER, 0.25f * norme(s->v.v) * ETAPE * etapes);
    if (!(atteint <= sur)) {
        if (g_trace) api->log("kill cam: this shot could be the last, but from too far to be sure: %.0f to fly, sure up to %.0f of %.0f", atteint, sur, portee);
        return;
    }
    const int oui = film_tirage(s->v.cle, vaut);
    if (g_trace) api->log("kill cam: this shot should be the last: life %d, damage %d (%d more on the way), %.0f away, %.1f steps%s", vie, degats, route, d, etapes, oui ? "" : "; not this time");
    if (!oui) return;
    prendre();
    g_film_demande.ns = maintenant_ns(), g_film_demande.cle = entier_de(s->v.cle), g_film_demande.de = de, g_film_demande.ou = s->v.p, g_film_demande.etapes = etapes, g_film_demande.devance = route > 0;
    rendre();
}

// ------------------------------------------------------------------------------------------------------- le jeu, à cette étape

typedef struct {
    uint64_t fiche, etat;    // l'état du vaisseau du joueur
    int32_t gen;
    uint64_t vaisseau, camera;   // ce qui le mène ; la fiche de la caméra qui le suit
    int vole, dedans, libre;     // il vole, et le temps passe ; vu du cockpit ; ni figure, ni choc, ni scène : un film peut commencer
    int scene;                   // le niveau dirige la caméra ou le vaisseau
    V3 p, oeil;                  // où il est, où est cette caméra
    Q4 oeil_q;
    float champ;
} Lieu;
static int film_lieu(SarCpu *c, uint64_t vm, uint64_t moi, uint64_t fiche, Lieu *l) {
    Valeur v;
    *l = (Lieu){.fiche = fiche, .etat = bonne(fiche) ? objet_de(fiche, lire_i(fiche + 0x40)) : 0};
    if (!est_type(l->etat, TYPE_ARWING)) return 0;
    l->gen = lire_i(fiche + 0x40);
    moteur(c, F_TEMPS, vm, NULL, &v);
    l->vole = lire_i(l->etat + 0x38) == 3 && reel(&v) > 0;
    l->scene = (lire_o(l->etat + 0xdb) | lire_o(l->etat + 0x20f) | lire_o(l->etat + 0x210)) & 1;
    l->vaisseau = objet_lie(c, vm, moi, 0x50, NULL);
    const uint64_t cam = l->vaisseau ? objet_lie(c, vm, l->vaisseau, 0x130, NULL) : 0, k = est_type(cam, TYPE_CAMERA) ? lire64(cam + 0x30) : 0;
    if (!bonne(k)) return 1;
    l->scene |= lire_o(cam + 0xec) & 1;
    memcpy(&v, sar_guest_ptr(k + 0x48), sizeof v);
    const uint64_t o = v.o[16] == 0x12 && resoudre(c, vm, cam, &v) ? objet_du(&v) : 0;
    if (!o) return 1;
    const uint64_t camera = fiche_du(&v), lui = lire64(l->vaisseau + 8);
    l->champ = lire_f(o + 0x44);
    if (!(l->champ > 5 && l->champ < 150) || !position(c, vm, entite_de(camera), &l->oeil) || !rotation(c, vm, camera, &l->oeil_q)) return 1;
    if (!bonne(lui) || !entite_de(lui) || !position(c, vm, entite_de(lui), &l->p)) return 1;
    l->camera = camera, l->dedans = vue_interieure(l->etat, cam);
    const uint64_t e = l->etat;
    l->libre = l->vole && !l->scene && lire_o(o + 0x60) & 1 && !(lire_o(l->vaisseau + 0x218) & 1) && lire_f(e + 0xac) > 0 && !lire_i(e + 0x44) &&
               !((lire_o(e + 0xdf) | lire_o(e + 0x209) | lire_o(e + 0x20a)) & 1);
    return 1;
}
// L'œil du joueur, pour que les effets ne touchent que son image (celui de l'effet du jeu qui suit la même caméra)
static int film_masque(SarCpu *c, uint64_t vm, const Lieu *l) {
    uint64_t f[8], cam = 0;
    const int n = requete(c, vm, TYPE_FLOU, NOM_FLOU, 0, f, 8), lie = objet_lie(c, vm, l->vaisseau, 0x130, &cam) != 0;
    int seul = 0, autres = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t o = bonne(f[i]) ? objet_de(f[i], lire_i(f[i] + 0x40)) : 0;
        uint64_t sienne = 0;
        const int a = o && objet_lie(c, vm, o, 0xa0, &sienne), masque = o ? lire_i(o + 0x3c) : 0;
        if (g_trace)
            api->log("kill cam: blur effect %d of %d: object %d, its camera %d %llx, the ship's %d %llx, mask %x, priority %d, enabled %d", i + 1, n, o != 0, a, (unsigned long long)sienne, lie,
                     (unsigned long long)cam, (unsigned)masque, o ? lire_i(o + 0x38) : 0, o ? lire_o(o + 0x4c) & 1 : 0);
        if (a && lie && sienne == cam) return masque;
        if (masque) seul = masque, autres++;
    }
    if (g_trace && !n) api->log("kill cam: no blur effect of the game's found");
    return autres == 1 ? seul : 0;   // un seul joueur : s'il n'y en a qu'un, c'est le sien
}
static void film_jauges(SarCpu *c, uint64_t vm, int montrees) {   // toutes celles du jeu, comme son menu de pause les cache
    uint64_t f[4];
    const int n = requete(c, vm, TYPE_JAUGES, NOM_JAUGES, 0, f, 4);
    for (int i = 0; i < n; i++) {
        if (!bonne(f[i])) continue;
        const Valeur oui = valeur(3, &montrees, 1);
        const struct { uint64_t valeurs; int32_t n, place; uint64_t rien; } liste_ = {(uint64_t)(uintptr_t)&oui, 1, -16, 0};   // voir panneau()
        const uint64_t ou = (uint64_t)(uintptr_t)&liste_, mot = g_main + CACHER_JAUGES, lui[2] = {f[i], (uint32_t)lire_i(f[i] + 0x40)};
        const int attendre = 0;
        const Valeur a[4] = {valeur(0xf, &mot, 8), valeur(0x12, lui, sizeof lui), valeur(0x15, &ou, 8), valeur(3, &attendre, 1)};
        Valeur r;
        moteur(c, F_EVENEMENT, vm, a, &r);
    }
    if (g_trace) api->log("kill cam: the game's gauges %s (%d)", montrees ? "are back" : "are hidden", n);
}

// ------------------------------------------------------------------------------------------ ce qui est emprunté au jeu, et rendu

// Tout ce que le film change dans l'état du vaisseau est noté ici, et rendu : à sa fin, ou dès qu'il s'interrompt, à ce vaisseau-là
// tant qu'il existe, quel que soit celui qui vole. Pendant une scène du jeu, qui a peut-être pris les mêmes choses, tout attend sa
// fin ; sauf la vue du dehors, voir film_rendre_dehors(). Les jauges n'appartiennent pas au vaisseau : elles reviennent même si c'est
// un autre qui vole. Un seul fil, celui du réticule.
static struct { uint64_t fiche; int32_t gen; int camera, intouchable, reticule, jauges, reste; } g_prets;   // reste : étapes où il est encore protégé

static int film_a_rendre(void) { return g_prets.camera | g_prets.intouchable | g_prets.reticule | g_prets.jauges | (g_prets.reste > 0); }
static uint64_t film_prete(void) { return g_prets.fiche ? objet_de(g_prets.fiche, g_prets.gen) : 0; }   // l'état du vaisseau à qui l'on doit
// Le réticule est un autre, mais ce vaisseau attend encore qu'on lui rende sa vue : tant que la caméra est prise, il ne semble pas voler
static int film_a_lui(uint64_t fiche) { return fiche && g_prets.camera && fiche == g_prets.fiche && lire_i(fiche + 0x40) == g_prets.gen; }
static void film_ecrire(SarCpu *c, uint64_t vm, int p, int oui) {
    const Valeur e = valeur_composant((Cle){g_prets.fiche, g_prets.gen, -1});
    ecrire_booleen(c, vm, &e, p, oui);
}
static void film_proteger(SarCpu *c, uint64_t vm, uint64_t etat) {   // le jeu ne le protège pas lui-même, ou plus
    if (g_film_sans & SANS_PROTECTION || lire_o(etat + 0xd5) & 1) return;
    film_ecrire(c, vm, P_INTOUCHABLE, 1), g_prets.intouchable = 1;
}
// La vue du dehors n'attend jamais, même pendant une scène du jeu : elle est à nous tant que g_film_dehors le dit, car le jeu ne force
// pas la sienne quand elle l'est déjà (request_focus_cam). Et un vaisseau qui ferait une étape avec elle la prendrait pour une scène
// forcée qui finit : il se remettrait à voler (movement_state 3), fût-il au milieu d'une autre, et plus rien ne le protégerait (0x91dc100).
static void film_rendre_dehors(SarCpu *c, uint64_t vm) {
    if (atomic_exchange(&g_film_dehors, 0) && film_prete()) film_ecrire(c, vm, P_CAMERA, 0);
    g_prets.camera = 0;
}
// Avec le réticule : un peu avant la fin, car ce qui est écrit ne se voit qu'à l'étape suivante
static void film_rendre_vue(SarCpu *c, uint64_t vm) {
    film_rendre_dehors(c, vm);
    if (g_prets.reticule && film_prete()) film_ecrire(c, vm, P_RETICULE_VU, 1);
    g_prets.reticule = 0;
}
static void film_emprunter(SarCpu *c, uint64_t vm, const Lieu *l) {
    const int sans = g_film_sans, lui = l->fiche == g_prets.fiche && l->gen == g_prets.gen, deja = lui && g_prets.intouchable, jauges = g_prets.jauges;
    if (!lui && film_prete()) {   // un autre vaisseau que celui du dernier film : le premier retrouve tout maintenant
        film_rendre_vue(c, vm);
        if (g_prets.intouchable) film_ecrire(c, vm, P_INTOUCHABLE, 0);
    }
    g_prets.fiche = l->fiche, g_prets.gen = l->gen, g_prets.reste = FILM_PROTEGE, g_prets.intouchable = deja;
    film_proteger(c, vm, l->etat);
    g_prets.reticule = !(sans & SANS_RETICULE) && lire_o(l->etat + 0xd8) & 1;
    if (g_prets.reticule) film_ecrire(c, vm, P_RETICULE_VU, 0);
    g_prets.camera = l->dedans && !(sans & SANS_DEHORS);   // le jeu montre alors le vaisseau, et non le cockpit
    atomic_store(&g_film_dehors, g_prets.camera ? jeton(l->fiche) : 0);
    if (g_prets.camera) film_ecrire(c, vm, P_CAMERA, 1);
    g_prets.jauges = jauges || !(sans & SANS_JAUGES);
    if (g_prets.jauges) film_jauges(c, vm, 0);
}
// À chaque étape sans film, tant qu'il reste quelque chose à rendre
static void film_rendre_reste(SarCpu *c, uint64_t vm, const Lieu *l) {
    const uint64_t o = film_prete();
    if (g_prets.camera) film_rendre_dehors(c, vm);
    if (l->scene || (o && (lire_o(o + 0xdb) | lire_o(o + 0xdf)) & 1)) return;   // (+0xdf : le jeu, ou nous jusqu'à l'étape suivante)
    if (g_prets.reticule) film_rendre_vue(c, vm);
    if (g_prets.jauges && l->vole) film_jauges(c, vm, 1), g_prets.jauges = 0;
    if (!o) g_prets.intouchable = g_prets.reste = 0;   // il n'est plus : son état est parti avec lui
    if (g_prets.reste <= 0 || !l->vole) return;
    film_proteger(c, vm, o);
    if (--g_prets.reste > 0 || !g_prets.intouchable) return;
    film_ecrire(c, vm, P_INTOUCHABLE, 0), g_prets.intouchable = 0;
    if (g_trace) api->log("kill cam: the ship can be hit again");
}

// ---------------------------------------------------------------------------------------------------------- choisir une prise

// Du milieu de l'ennemi à son bord, d'après ses boîtes de collision ; 0 : trop grand, il n'y en a pas de film
static float film_rayon(SarCpu *c, uint64_t vm, uint64_t fiche, V3 centre) {
    uint64_t f[24];
    float r = 0;
    int grandes = 0;
    attendre_physique(c, vm);   // avant boite_physique
    const int n = entite_de(fiche) ? formes(entite_de(fiche), -1, f, 24) : 0;
    for (int i = 0; i < n; i++) {
        Bloc b = {.rond = 0};
        const int bon = bloc_de(c, vm, f[i], &b);   // 0 : inconnue, ou un maillage de 450 ou plus
        const float d = norme(moins(b.p, centre)), g = fmaxf(b.demi.x, fmaxf(b.demi.y, b.demi.z));
        if (bon && d < 700 && g < 700) r = fmaxf(r, d + g);
        else grandes += g >= 450;
    }
    return r > 0 ? borne(1.1f * r, 55, 400) : grandes ? 0 : 90;
}
typedef struct { Regard g; int sur; } Yeux;
static Yeux film_yeux(SarCpu *c, uint64_t vm, const Lieu *l) {
    Yeux y = {.sur = 0};
    const uint64_t armes = l->vaisseau ? objet_lie(c, vm, l->vaisseau, 0x100, NULL) : 0;
    y.sur = armes && regard_de(armes, &y.g);
    if (y.sur) attendre_physique(c, vm);
    return y;
}
// Rien entre cette place et l'ennemi, ni juste derrière la caméra ? Dans les deux sens : le dos d'un mur n'arrête aucun rayon.
static int film_voit(SarCpu *c, uint64_t vm, const Yeux *y, V3 de, V3 cible, float rayon, Cle cle) {
    V3 ou;
    uint64_t qui;
    const V3 u = unitaire(moins(de, cible));
    const But but = {cible, rayon + 20, cle};
    if (!y->sur) return 1;
    return degage(c, vm, &y->g, de, cible, &but, &ou, &qui) && degage(c, vm, &y->g, plus(cible, fois(u, rayon + 5)), plus(de, fois(u, 60)), &but, &ou, &qui);
}
// La première place de ce genre d'où l'on voit tout, essayée au début, à l'impact et un peu après. f : ce que l'on sait de l'ennemi
static int film_placer(SarCpu *c, uint64_t vm, const Yeux *y, int genre, Film *f) {
    const unsigned des = film_hasard();
    const int fin = genre == PRISE_EPAVE;
    const float d = norme(moins(f->cible, f->prise.depart)), arrive = fin ? 0 : f->duree;
    for (int i = 0; ; i++) {
        Prise p = f->prise;
        if (!prise_variante(genre, des, i, &p)) return 0;
        int bon = 1;
        for (int k = 0; k < 3 && bon; k++) {
            const V3 la = plus(f->cible, fois(f->vitesse, fin ? 0.06f * (float)k : k ? f->etapes * ETAPE : 0));
            p.ecart = moins(genre == PRISE_SUIVRE ? la : f->cible, p.depart);
            const Moment m = {.t = k == 0 ? 0 : k == 1 ? arrive : arrive + 1.2f, .impact = k == 2 ? 1.2f : k == 1 || fin ? 0.01f : -1, .parcouru = k ? d : PAS_LASER,
                              .cible = la, .ancre = la, .tir = k ? la : f->prise.depart};
            bon = film_voit(c, vm, y, prise_cadre(&p, &m).p, la, p.rayon, f->cle);
        }
        if (bon) {
            f->prise = p, f->suite += 2, f->t0 = f->t;
            return 1;
        }
    }
}

// ------------------------------------------------------------------------------------------------ ceux qui meurent sous nos yeux

typedef struct { Cle cle; V3 p, v; float hauteur, rayon; int vaut; uint32_t vu, disparu; } Proie;
static struct { Proie p[64]; int n; int abattus; uint32_t quand; } g_guet;   // quand : l'étape où le compte des ennemis abattus est monté ; un seul fil

static void film_oublier(void) { g_guet.n = 0, g_guet.abattus = -1, g_guet.quand = 0; }
// À chaque étape du ralenti : ceux qui sont devant ; et si l'un d'eux vient de mourir par le joueur, le rend.
static int film_guetter(SarCpu *c, uint64_t vm, const Lieu *l, Proie *mort) {
    static uint64_t fiches[REQUETE_MAX];   // un seul fil à la fois
    const int abattus = lire_i(l->etat + 0x6c);
    const V3 devant = q_avant(l->oeil_q);
    int trouve = 0, mesures = 0, reste = 0;
    if (g_guet.abattus >= 0 && abattus > g_guet.abattus) g_guet.quand = g_etape;
    g_guet.abattus = abattus;
    const int compte = g_guet.quand && g_etape - g_guet.quand <= 6;   // il vient d'en abattre un
    for (int i = 0; i < g_guet.n; i++) {
        Proie *q = &g_guet.p[i];
        const uint64_t o = objet_de(q->cle.rec, q->cle.gen);
        const int mode = o ? lire_i(o + 0x3c) : 0, par = o ? lire_i(o + 0x6c) : 0;   // par : qui l'a touché en dernier
        if (mode == 2) {
            const V3 p = v3(-lire_f(o + 0x84), -lire_f(o + 0x88), lire_f(o + 0x8c) + q->hauteur);
            const uint32_t pas = g_etape - q->vu;
            if (fini(p) && norme(moins(p, q->p)) > 0.01f && pas) q->v = fois(moins(p, q->p), 1 / (ETAPE * (float)pas)), q->p = p, q->vu = g_etape;
            q->disparu = 0;
        } else {
            if (!q->disparu) q->disparu = g_etape;
            // le sien, à coup sûr ; sinon, celui qui n'est plus là quand son compte monte, et que personne d'autre n'a touché
            const int sien = par == 1 || par == 105 || par == 111, bon = mode == 3 && sien ? 2 : compte && (sien || !par);
            if (q->vaut && bon > trouve) *mort = *q, trouve = bon;
            if (bon || g_etape - q->disparu > 6) continue;   // plus à guetter
        }
        g_guet.p[reste++] = *q;
    }
    g_guet.n = reste;
    if (trouve) return 1;
    const int n = requete(c, vm, 0x8bea816f, TYPE_ENNEMI, 0, fiches, REQUETE_MAX);
    for (int i = 0; i < n && g_guet.n < 64 && mesures < 4; i++) {
        const uint64_t f = fiches[i], o = bonne(f) ? objet_de(f, lire_i(f + 0x40)) : 0;
        if (!o || lire_i(o + 0x3c) != 2 || !(lire_o(o + 0xf4) & 1)) continue;
        const Cle k = {f, lire_i(f + 0x40), -1};
        const V3 p = v3(-lire_f(o + 0x84), -lire_f(o + 0x88), lire_f(o + 0x8c)), e = moins(p, l->p);
        const float d = norme(e);
        if (!fini(p) || !(d > 250 && d < FILM_PORTEE) || scalaire(e, devant) < 0.5f * d) continue;
        int j = 0;
        while (j < g_guet.n && !meme_ennemi(g_guet.p[j].cle, k)) j++;
        const int vaut = j < g_guet.n ? 0 : film_vaut(o);
        if (!vaut) continue;
        Proie q = {.cle = k, .p = p, .hauteur = isfinite(lire_f(o + 0xa0)) ? borne(lire_f(o + 0xa0), -300, 300) : 0, .vaut = vaut, .vu = g_etape};
        q.p.z += q.hauteur, q.rayon = film_rayon(c, vm, f, q.p), mesures++;
        if (q.rayon <= 0) q.vaut = 0;   // retenu quand même : une seule mesure
        g_guet.p[g_guet.n++] = q;
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------- à l'étape

static const char *const kPhases[] = {"none", "approach", "impact", "return"};
static const char *const kPrises[] = {"following the shot", "at the enemy", "beside the wreck"};

static void film_boum(Film *f, uint64_t ns) {
    static const float force[] = {0, 0.5f, 0.8f, 1.0f};
    const float k = force[reglage(R_SECOUSSE)];
    f->ns_impact = ns;
    sonner(SON_IMPACT);
    if (hud && k > 0) hud->rumble(0.95f * k, 0.5f * k, 240);
}
// La vitesse du jeu voulue pour la prochaine étape
static float film_allure(const Film *f) {
    const float choisie = borne((float)reglage(R_VITESSE), 20, 80) / 100;
    if (f->phase == FILM_RETOUR) return fminf(choisie, f->glisse ? 0.40f : 0.45f);
    if (f->phase == FILM_APPROCHE) {
        const float reste = f->etapes - (float)(g_etape - f->debut);
        return reste <= 2 ? 0.10f : vitesse_pour(reste, fmaxf(f->duree - f->t, 0.25f), 0.10f, 0.5f);
    }
    if (f->impact < 0.42f) return g_effets_surs ? 0.12f : 0.20f;
    // il tombe encore, et de plus en plus vite s'il n'en finit pas ; il a éclaté : de nouveau au plus lent
    return f->parti < 0 ? melanger(0.40f, 0.90f, marche(0.6f, 1.6f, f->impact)) : g_effets_surs ? 0.15f : 0.30f;
}
static void film_finir(SarCpu *c, uint64_t vm, Film *f, const Lieu *l, int entier, const char *cause, uint64_t ns) {
    if (g_trace) api->log("kill cam: over after %.2f s (%s): %s", f->t, kPhases[f->phase], cause);
    f->phase = FILM_RIEN;
    PUBLIER(g_film, *f);
    atomic_store(&g_film_f, 0), atomic_store(&g_film_approche, 0), atomic_store(&g_film_avale, 0), atomic_store(&g_film_passer, 0), atomic_store(&g_film_pret, 0);
    atomic_store(&g_film_fini, entier ? ns : 0);
    g_prets.reste = FILM_PROTEGE;
    film_oublier();
    film_rendre_reste(c, vm, l);
}
static void film_revenir(SarCpu *c, uint64_t vm, Film *f, const Lieu *l, int vite, const char *cause) {
    V3 de;
    prendre();
    de = g_film_vu.p;
    rendre();
    const V3 vue = moins(f->cible, de);
    f->phase = FILM_RETOUR, f->retour = 0, f->pas_retour = f->arrive = 0;
    f->glisse = !vite && !f->dedans && ecart_angle(vue, q_avant(l->oeil_q)) < 75;
    if (f->glisse) {   // le chemin est-il libre ? Le vaisseau, lui, n'arrête pas ces rayons
        const Yeux y = film_yeux(c, vm, l);
        f->glisse = film_voit(c, vm, &y, de, l->oeil, 5, (Cle){0});
    }
    f->duree_retour = f->glisse ? borne(norme(moins(l->oeil, de)) / 6000, 0.40f, 0.70f) : vite ? 0.25f : 0.38f;
    if (f->dedans) film_rendre_vue(c, vm);   // le cockpit doit être là quand on y revient
    if (g_trace) api->log("kill cam: going back after %.2f s, %s in %.2f s: %s", f->t, f->glisse ? "in one move" : "with a cut", f->duree_retour, cause);
}
static int film_commencer(SarCpu *c, uint64_t vm, Film *f, const Lieu *l, uint64_t ns) {
    static int32_t suite = 0x4B430000;
    Film g = {.phase = FILM_APPROCHE, .etat = l->fiche, .etat_gen = l->gen, .camera = l->camera, .dedans = l->dedans, .suite = suite, .impact = -1, .parti = -1, .debut = g_etape};
    Proie mort = {0};
    int genre;
    const char *quoi = NULL;
    prendre();
    const uint64_t quand = g_film_demande.ns;
    const int devance = g_film_demande.devance;
    g.cle = g_film_demande.cle, g.prise.depart = g_film_demande.de, g.cible = g_film_demande.ou, g.etapes = g_film_demande.etapes;
    g_film_demande.ns = 0;
    rendre();
    uint64_t o = quand && ns - quand < 400000000u ? objet_de(g.cle.rec, g.cle.gen) : 0;
    const Yeux y = o || g_guet.n ? film_yeux(c, vm, l) : (Yeux){.sur = 0};
    if (o && lire_i(o + 0x3c) == 2) {
        V3 p;
        Vise s;
        LIRE(s, g_vise);
        if (meme_ennemi(s.v.cle, g.cle) && fini(s.v.v)) g.vitesse = s.v.v;
        g.hauteur = isfinite(lire_f(o + 0xa0)) ? borne(lire_f(o + 0xa0), -300, 300) : 0;
        if (position(c, vm, entite_de(g.cle.rec), &p)) g.cible = p, g.cible.z += g.hauteur;
        g.axe = unitaire(moins(g.cible, g.prise.depart)), g.prise.rayon = film_rayon(c, vm, g.cle.rec, g.cible);
        const int style = reglage(R_FILM_STYLE), suivre = g.etapes >= 5 && !devance && (style == 1 || (style == 0 && film_hasard() % 100 < 60));
        for (int k = 0; k < 2 && !quoi && g.prise.rayon > 0; k++) {   // l'autre genre, si rien ne va dans le premier
            genre = suivre == !k ? PRISE_SUIVRE : PRISE_CIBLE;
            if (genre == PRISE_SUIVRE && (g.etapes < 5 || style == 2 || devance)) continue;   // devancé : un autre tir l'abattrait sous ses yeux
            g.duree = (genre == PRISE_SUIVRE ? 1.5f : 0.9f) * film_longueur();
            if (film_placer(c, vm, &y, genre, &g)) quoi = kPrises[genre];
        }
        if (!quoi && g_trace) api->log("kill cam: no clear view of the shot");
    }
    if (!quoi && film_guetter(c, vm, l, &mort) && film_assez(mort.vaut) && film_tirage(mort.cle, mort.vaut)) {
        o = objet_de(mort.cle.rec, mort.cle.gen);
        g.phase = FILM_IMPACT, g.impact = 0, g.parti = o ? -1 : 0;
        g.cle = mort.cle, g.cible = mort.p, g.vitesse = norme(mort.v) < 4000 ? mort.v : v3(0, 0, 0), g.hauteur = mort.hauteur;
        g.prise.depart = l->p, g.prise.rayon = mort.rayon;
        if (film_placer(c, vm, &y, PRISE_EPAVE, &g)) quoi = kPrises[PRISE_EPAVE];
        else if (g_trace) api->log("kill cam: no clear view of the wreck");
    }
    if (!quoi) return 0;
    suite += 16;
    g.masque = g_film_flou_sur ? film_masque(c, vm, l) : 0;
    prendre();
    g_film_vu.p = l->oeil, g_film_vu.recul = 0, g_film_vu.n = 0, g_film_vu.etape = g_etape, g_film_trait.cle = (Cle){0};
    rendre();
    film_emprunter(c, vm, l);
    atomic_store(&g_film_passer, 0);
    if (g_trace)
        api->log("kill cam: %s, %s %.0f, turned %.0f up %.0f, enemy %.40s at (%.0f, %.0f, %.0f), radius %.0f, %.0f away, %.1f steps, %.2f s, %s, camera mask %x", quoi, g.prise.cote < 0 ? "left" : "right", g.prise.cote,
                 g.prise.theta, g.prise.phi, o ? nom_type(lire64(o)) : "gone", g.cible.x, g.cible.y, g.cible.z, g.prise.rayon, norme(moins(g.cible, l->p)), g.etapes, g.duree, g.dedans ? "from the cockpit" : "from outside", (unsigned)g.masque);
    if (g.phase == FILM_IMPACT) film_boum(&g, ns);
    else sonner(SON_FILM);
    *f = g;
    return 1;
}
// Une étape du film ; rend pourquoi il s'interrompt, NULL s'il continue
static const char *film_mener(SarCpu *c, uint64_t vm, Film *f, const Lieu *l, uint64_t ns) {
    if (l->fiche != f->etat || l->gen != f->etat_gen || !l->etat) return "another ship";
    if (!l->vole) return "the game is paused, or the ship no longer flies";
    if (!l->camera || l->camera != f->camera) return "another camera";
    if (l->scene || (lire_o(l->etat + 0xdf) & 1 && !atomic_load(&g_film_dehors))) return "the game directs the scene";
    if (a_plusieurs(ns / 1000000u)) return "someone else is flying";
    prendre();
    const uint32_t vue = g_film_vu.etape;
    const V3 de = g_film_vu.p;
    rendre();
    if (g_etape - vue > 3) return "the camera is not drawn";
    if (f->t > FILM_MAX) return "too long";

    const float dt = ETAPE / borne((float)atomic_load(&g_facteur) / 1000, 0.1f, 1);
    const uint64_t o = objet_de(f->cle.rec, f->cle.gen);
    const int mode = o ? lire_i(o + 0x3c) : 0;
    V3 p;
    f->t += dt;
    if (f->impact >= 0) f->impact += dt;
    if (f->parti >= 0) f->parti += dt;
    if (o && mode >= 2 && position(c, vm, entite_de(f->cle.rec), &p)) {
        p.z += f->hauteur;
        const V3 v = fois(moins(p, f->cible), 1 / ETAPE);
        if (norme(v) < 6000) f->vitesse = plus(fois(f->vitesse, 0.7f), fois(v, 0.3f));
        f->cible = p;
    } else f->vitesse = fois(f->vitesse, 0.85f), f->cible = plus(f->cible, fois(f->vitesse, ETAPE));
    film_proteger(c, vm, l->etat);   // le jeu a pu l'ôter
    const float faites = (float)(g_etape - f->debut);
    const Yeux y = f->phase < FILM_RETOUR ? film_yeux(c, vm, l) : (Yeux){.sur = 0};
    if (f->phase == FILM_APPROCHE) {
        if (mode != 2) {
            f->phase = FILM_IMPACT, f->impact = 0, f->parti = o ? -1 : 0;
            if (f->prise.genre == PRISE_SUIVRE) f->prise.ecart = moins(f->cible, f->prise.depart);
            film_boum(f, ns);
            if (f->prise.genre == PRISE_SUIVRE && faites < f->etapes - 2.5f) {   // un autre tir l'a eu avant : une coupe, à côté de lui
                Film g = *f;
                g.prise.depart = l->p;
                if (film_placer(c, vm, &y, PRISE_EPAVE, &g)) *f = g;
            }
        } else if (faites > f->etapes + 4) {
            if (g_trace) api->log("kill cam: it survived, life %d", lire_i(o + 0x348));
            film_revenir(c, vm, f, l, 0, "it survived");
        }
    } else if (f->phase == FILM_IMPACT) {
        const float longueur = film_longueur();
        if (f->parti < 0 && (!o || mode < 2)) f->parti = 0;
        if (f->parti > (g_effets_surs ? 0.95f : 1.1f) * longueur) film_revenir(c, vm, f, l, 0, "it is gone");
        else if (f->parti < 0 && f->impact > 0.42f + 1.5f * longueur) film_revenir(c, vm, f, l, 0, "it still falls");
    } else {
        f->retour += dt, f->pas_retour++;
        if (f->retour + 2.5f * dt >= f->duree_retour && f->pas_retour > (f->dedans ? 3 : 0)) film_rendre_vue(c, vm);
        if (f->retour >= f->duree_retour + (f->dedans ? 3 * dt : 0) && ++f->arrive > (f->glisse ? 2 : 0)) return "";   // fini
    }
    if (f->phase < FILM_RETOUR) {
        // La prise continue-t-elle ? Un mur passe, ou le joueur en a assez
        f->bouche = g_etape != f->debut + 1 && norme(moins(de, f->cible)) > f->prise.rayon && !film_voit(c, vm, &y, de, f->cible, f->prise.rayon, f->cle) ? f->bouche + 1 : 0;
        if (f->bouche >= 2) film_revenir(c, vm, f, l, 1, "something is in the way");
        else if (atomic_exchange(&g_film_passer, 0)) film_revenir(c, vm, f, l, 1, "the player skips it");
        else if (!reglage(R_FILM)) film_revenir(c, vm, f, l, 1, "turned off");
    }
    return NULL;
}
// moi : le réticule du joueur ; pilote : il vole ; fiche : l'état de son vaisseau. Rend 1 si un film le tient : il ne pilote pas.
static int film_etape(SarCpu *c, uint64_t vm, uint64_t moi, int pilote, uint64_t fiche, uint64_t ns) {
    static Film f;
    Lieu l;
    if (!g_film_sur || (!f.phase && !film_a_rendre() && !reglage(R_FILM))) {
        atomic_store(&g_film_pret, 0);
        return 0;
    }
    film_lieu(c, vm, moi, fiche, &l);
    if (!f.phase) {
        Montre m;
        LIRE(m, g_montre);
        film_rendre_reste(c, vm, &l);
        const uint64_t t = ns / 1000000u, fini_ = atomic_load(&g_film_fini);
        const int pret = reglage(R_FILM) && hud && m.actif && pilote && l.libre && l.camera && !a_plusieurs(t) && !(fini_ && ns - fini_ < 1500000000u);
        atomic_store(&g_film_pret, pret);
        if (!pret) {
            film_oublier();
            return 0;
        }
        Vise s;
        LIRE(s, g_vise);
        const uint64_t o = s.v.actif ? objet_de(s.v.cle.rec, s.v.cle.gen) : 0;
        const int vaut = o ? film_vaut(o) : 0;
        prendre();
        g_film_vise.cle = s.v.cle, g_film_vise.vaut = vaut;
        rendre();
        if (!film_commencer(c, vm, &f, &l, ns)) return 0;
    } else {
        const char *fin = film_mener(c, vm, &f, &l, ns);
        if (fin) {
            film_finir(c, vm, &f, &l, !*fin, *fin ? fin : "done", ns);
            return 0;
        }
    }
    const float allure = film_allure(&f);
    PUBLIER(g_film, f);
    atomic_store(&g_film_ns, ns), atomic_store(&g_film_f, (int)(allure * 1000 + 0.5f));
    atomic_store(&g_film_approche, f.phase == FILM_APPROCHE);
    atomic_store(&g_film_avale, f.phase < FILM_RETOUR ? f.t > 0.7f ? 2 : 1 : 0);
    hud->show(500);
    if (g_trace)
        api->log("kill cam: step %u, %s, %.2f s (impact %.2f, gone %.2f, back %.2f), speed %.2f -> %.2f, enemy (%.0f, %.0f, %.0f), ship (%.0f, %.0f, %.0f), life %.0f, untouchable %d", g_etape - f.debut, kPhases[f.phase], f.t, f.impact, f.parti,
                 f.retour, atomic_load(&g_facteur) / 1000.0, allure, f.cible.x, f.cible.y, f.cible.z, l.p.x, l.p.y, l.p.z, lire_f(l.etat + 0xac), lire_o(l.etat + 0xd5) & 1);
    return 1;
}

// ----------------------------------------------------------------------------------------------------- le vaisseau, et le tir

// Avant l'étape d'un vaisseau (late_tick) ; moi : ce qui le mène. Rend 1 si elle n'a pas lieu : c'est celui du joueur, et un film passe.
static int film_fige(SarCpu *c, uint64_t vm, uint64_t moi) {
    uint64_t fiche = 0, dehors = atomic_load(&g_film_dehors);
    const int tient = film_tient(maintenant_ns()) && !(g_film_sans & SANS_ARRET);
    if (!tient && !dehors) return 0;
    Valeur v;
    const uint64_t etat = objet_lie(c, vm, moi, 0xa0, &fiche);
    prendre();
    const int lui = tient && etat && g_film.phase && g_film.etat == fiche && g_film.etat_gen == lire_i(fiche + 0x40);
    rendre();
    if (lui && lire_i(etat + 0x38) == 3) {
        moteur(c, F_TEMPS, vm, NULL, &v);
        if (reel(&v) > 0) return 1;
    }
    // Elle a donc lieu : une scène ou une pause a commencé depuis le passage du réticule, ou il ne passe plus. Pas avec notre vue du
    // dehors (voir film_rendre_dehors) : écrit d'ici, sur son fil et avant lui, il le lit déjà changé, comme son stick (avant_vol).
    if (etat && dehors && dehors == jeton(fiche) && atomic_compare_exchange_strong(&g_film_dehors, &dehors, 0)) {
        const Valeur e = valeur_composant((Cle){fiche, lire_i(fiche + 0x40), -1});
        ecrire_booleen(c, vm, &e, P_CAMERA, 0);
        if (g_trace) api->log("kill cam: the ship moves on by itself, so its outside view is given back at once");
    }
    return 0;
}
// Un laser du joueur, pendant l'approche : ceux de cette salve finissent sur l'ennemi, et l'un d'eux est celui que la caméra suit.
static void film_guider(SarCpu *c, uint64_t vm, uint64_t moi) {
    const uint64_t fiche = lire64(moi + 8);
    if (lire_i(moi + 0xb4) != 1 || lire_u(moi + 0xa8) > 2 || (lire_o(moi + 0x40) | lire_o(moi + 0xcc)) & 1 || !bonne(fiche) || !entite_de(fiche)) return;
    Film f;
    V3 p;
    Q4 q;
    LIRE(f, g_film);
    if (f.phase != FILM_APPROCHE || !position(c, vm, entite_de(fiche), &p) || !rotation(c, vm, fiche, &q)) return;
    const V3 e = moins(p, f.prise.depart);
    const float s = scalaire(e, f.axe), prevu = PAS_LASER * (float)(g_etape - f.debut);
    if (s < -400 || norme(moins(e, fois(f.axe, s))) > 150 + 0.1f * fmaxf(s, 0) || ecart_angle(q_avant(q), f.axe) > 14) return;
    const Cle k = {fiche, lire_i(fiche + 0x40), -1};
    const float ecart = fabsf(s - prevu);
    prendre();
    if (!g_film_trait.cle.rec ? ecart < 600 : !objet_de(g_film_trait.cle.rec, g_film_trait.cle.gen) && ecart < 600) g_film_trait.cle = k, g_film_trait.ecart = s - prevu;
    rendre();
    float angle = 0;
    if (g_film_sans & SANS_GUIDE || !flechir(&q, p, interception(p, f.cible, f.vitesse, LASER_VITESSE, LASER_BOITE), 10, &angle) || angle < 0.05f) return;
    const Valeur a[2] = {valeur_entite(entite_de(fiche)), valeur(7, &q, sizeof q)};
    Valeur r;
    moteur(c, F_TOURNER, vm, a, &r);
}
static void sur_projectile(SarCpu *c) {   // laser_projectile, tick
    if (atomic_load(&g_film_approche)) {
        uint64_t vm, garde[31];
        const uint64_t moi = instance(c->x[0], &vm);
        memcpy(garde, c->x, sizeof garde);
        if (moi) film_guider(c, vm, moi);
        memcpy(c->x, garde, sizeof garde);
    }
    api->call_original(c);
}

// ------------------------------------------------------------------------------------------------------------------ la caméra

static Valeur nulle(uint8_t type) {
    Valeur v = {{0}};
    v.o[16] = type, v.o[17] = 1;
    return v;
}
static Valeur texte_vide(void) {
    static const char vide[8];
    const uint64_t p = (uint64_t)(uintptr_t)vide;
    return valeur(0xf, &p, 8);
}
static Valeur f_entier(int32_t n) { return valeur(1, &n, 4); }
static Valeur f_reel(float x) { return valeur(4, &x, 4); }
static Valeur f_oui(int oui) { return valeur(3, &oui, 1); }
// moi : la caméra du jeu dont on prend la place (local_projection_camera) ; ses plans restent les siens.
static int film_donner(SarCpu *c, uint64_t vm, uint64_t moi, V3 p, Q4 q, float champ, int32_t suite) {
    Valeur qui, r;
    moteur(c, F_PROPRIETAIRE, vm, NULL, &qui);
    if (qui.o[16] != 0x10 || !(qui.o[8] | qui.o[9])) return 0;
    const int siens = lire_o(moi + 0x62) & 1;
    const Valeur priorite = f_entier(lire_i(moi + 0x40) + 100), vide = texte_vide(), id = f_entier(suite);
    const Valeur vue[9] = {valeur(6, &p, sizeof p), valeur(7, &q, sizeof q), qui, vide, vide, id, nulle(6), nulle(6), priorite};
    const Valeur projection[11] = {f_entier(0), f_reel(champ), nulle(4), qui, siens ? f_reel(lire_f(moi + 0x4c)) : nulle(4), siens ? f_reel(lire_f(moi + 0x50)) : nulle(4), f_reel(lire_f(moi + 0x54)), vide, vide, id, priorite};
    moteur(c, F_VUE, vm, vue, &r);
    moteur(c, F_PROJECTION, vm, projection, &r);
    return 1;
}
// Le fond flou, comme au cinéma, et un élan vers le milieu de l'image quand la caméra file
static void film_effets(SarCpu *c, uint64_t vm, const Film *f, float net, float elan) {
    if (!f->masque) return;
    const int flou = reglage(R_FILM_FLOU) && !(g_film_sans & SANS_FLOU), file = elan > 0.01f && !(g_film_sans & SANS_ELAN);
    Valeur cmd, r;
    if (!flou && !file) return;
    const Valeur ordre = f_entier(0);
    moteur(c, F_CMD_DEBUT, vm, &ordre, &cmd);
    cmd.o[17] = 0;
    const Valeur oeil[2] = {cmd, f_entier(f->masque)};
    moteur(c, F_CMD_OEIL, vm, oeil, &r);
    if (flou) {
        const Valeur a[10] = {cmd, f_oui(1), f_reel(net), f_reel((float)g_film_lentille), f_reel((float)g_film_flou), f_reel(0.5f), f_entier(0), f_reel(0), f_entier(1), f_entier(f->suite)};
        moteur(c, F_CMD_NET, vm, a, &r);
    }
    if (file) {
        const float milieu[2] = {0, 0};
        const Valeur a[6] = {cmd, f_oui(1), f_reel(0.6f), f_reel(elan * (float)g_film_elan / 100), f_reel(0.3f), valeur(5, milieu, sizeof milieu)};
        moteur(c, F_CMD_ELAN, vm, a, &r);
    }
    moteur(c, F_CMD_FIN, vm, &cmd, &r);
}
// La caméra du jeu vient de se dessiner (moi : son objet). Dans cette phase tout est à sa place : l'ennemi et le tir sont relus.
static void film_filmer(SarCpu *c, uint64_t vm, uint64_t moi) {
    static struct { uint32_t debut, etape; V3 ancre; float t, parcouru; } d;   // un seul fil : cette caméra se dessine une fois par étape
    Film f;
    if (!film_tient(maintenant_ns())) return;
    LIRE(f, g_film);
    if (!f.phase || lire64(moi + 8) != f.camera || !(lire_o(moi + 0x60) & 1)) return;
    prendre();
    const Cle trait_ = g_film_trait.cle;
    rendre();
    V3 p, cible = f.cible;
    const uint64_t o = objet_de(f.cle.rec, f.cle.gen);
    if (o && lire_i(o + 0x3c) >= 2 && position(c, vm, entite_de(f.cle.rec), &p)) cible = p, cible.z += f.hauteur;
    const int neuf = d.debut != f.debut || !d.etape;
    const float dt = neuf ? 0 : fmaxf(f.t - d.t, 0);
    const int pas = neuf ? 0 : (int)(g_etape - d.etape);
    if (neuf) d.debut = f.debut, d.ancre = cible, d.parcouru = 0;
    d.ancre = plus(d.ancre, fois(moins(cible, d.ancre), 1 - expf(-dt / 0.22f)));
    d.t = f.t, d.etape = g_etape;
    // le tir : le sien s'il est connu, sinon là où il doit être
    d.parcouru += PAS_LASER * (float)(neuf ? 1 : pas);
    Moment m = {.t = f.t - f.t0, .impact = f.impact, .cible = cible, .ancre = d.ancre};
    if (objet_de(trait_.rec, trait_.gen) && entite_de(trait_.rec) && position(c, vm, entite_de(trait_.rec), &p)) {
        const float s = scalaire(moins(p, f.prise.depart), f.axe);
        if (s > -300 && fabsf(s - d.parcouru) < 900) d.parcouru = s, m.tir = p;
        else m.tir = plus(f.prise.depart, fois(f.axe, d.parcouru));
    } else m.tir = plus(f.prise.depart, fois(f.axe, d.parcouru));
    m.parcouru = d.parcouru;
    Cadre k = prise_cadre(&f.prise, &m);
    V3 ou = k.p;
    Q4 q = cadre_rotation(&k);
    float champ = k.champ;
    int32_t suite = f.suite;
    const int coupe = f.phase == FILM_RETOUR && !f.glisse && f.pas_retour >= (f.dedans ? 1 : 0);
    if (coupe && f.dedans) {   // le cockpit, rendu à l'étape d'avant, ne se dessine bien que de la caméra du jeu : elle a pour lui une autre projection
        prendre();
        g_film_vu.etape = g_etape;
        rendre();
        return;
    }
    if (f.phase == FILM_RETOUR && (f.glisse || coupe)) {
        V3 pj;
        Q4 qj;
        const float cj = lire_f(moi + 0x44);
        if (!position(c, vm, entite_de(f.camera), &pj) || !rotation(c, vm, f.camera, &qj)) return;
        if (f.glisse) {
            const float x = adouci(0, f.duree_retour, f.retour);
            ou = plus(ou, fois(moins(pj, ou), x)), q = q_glisser(q, qj, x), champ = melanger(champ, cj, x);
        } else ou = pj, q = qj, champ = cj * melanger(0.86f, 1, adouci(0, f.duree_retour, f.retour));
        // Arrivée sur la sienne, qui ne bouge pas, elle prend son numéro à l'étape suivante : la coupe ne se voit pas, et le jeu la reprend
        if (coupe || f.arrive > 1) suite = lire_i(moi + 0x3c);
    }
    if (!fini(ou) || !isfinite(champ) || !isfinite(q.w)) return;
    if (!film_donner(c, vm, moi, ou, q, borne(champ, 5, 120), suite)) return;
    // Net sur l'ennemi du début à la fin. Sur le tir d'abord, puis sur lui, tout le lointain était flou pendant l'approche : dans le jeu,
    // sur Venom, on ne voyait plus où l'on allait.
    const float loin = norme(moins(cible, ou));
    if (f.phase < FILM_RETOUR) film_effets(c, vm, &f, loin, f.prise.genre == PRISE_SUIVRE && f.impact < 0 ? marche(0, 0.3f, m.t) : 0);
    prendre();
    g_film_vu.p = ou, g_film_vu.recul = loin, g_film_vu.etape = g_etape, g_film_vu.n++;
    rendre();
    if (g_trace) api->log("kill cam: shot from (%.0f, %.0f, %.0f), %.0f from the enemy, field %.1f, cut %x, the bolt %s at %.0f", ou.x, ou.y, ou.z, loin, champ, (unsigned)suite, trait_.rec ? "found" : "supposed", m.parcouru);
}

// --------------------------------------------------------------------------------------------------- à chaque image présentée

// Depuis quand le dernier film est fini, en secondes ; négatif : il ne compte plus
static float film_apres(uint64_t ns) {
    const uint64_t q = atomic_load(&g_film_fini);
    const float s = q ? (float)(int64_t)(ns - q) * 1e-9f : -1;
    return s < FILM_GRACE + FILM_MONTEE ? fmaxf(s, q ? 0 : -1) : -1;
}
// La vitesse à donner au jeu : celle du film ; juste après, celle du ralenti (f), sans bond, et jamais d'un coup la normale
static float film_vitesse(uint64_t ns, float dt, float ecrit, float f, float choisie) {
    const int tient = film_tient(ns);
    const float s = film_apres(ns);
    if (!tient && s < 0) return f;
    const float but = tient ? (float)atomic_load(&g_film_f) / 1000 : fminf(f, melanger(fminf(choisie, 0.6f), 1, adouci(FILM_GRACE, FILM_GRACE + FILM_MONTEE, s)));
    const float x = ecrit * powf(but / ecrit, 1 - expf(-borne(dt, 0, 0.25f) / 0.07f));
    return fabsf(x / but - 1) < 0.01f ? borne(but, 0.1f, 1) : borne(x, 0.1f, 1);
}
// Les bandes du cinéma, et un éclat à l'impact
static void film_dessiner(const SarHudCanvas *c, Toile *t, uint64_t ns) {
    static float bande;
    static uint64_t avant;
    const float dt = avant ? borne((float)(ns - avant) * 1e-9f, 0, 0.1f) : 0, W = c->width, H = c->height;
    avant = ns;
    prendre();
    const int phase = film_tient(ns) ? g_film.phase : FILM_RIEN;
    const uint64_t impact = g_film.ns_impact;
    rendre();
    bande = borne(bande + (phase && phase < FILM_RETOUR ? dt / 0.22f : -dt / 0.30f), 0, 1);
    if (bande > 0) {
        const float h = fmaxf((H - W / 2.39f) / 2, 0.055f * H) * marche(0, 1, bande);
        const float haut[8] = {0, 0, W, 0, W, h, 0, h}, bas[8] = {0, H - h, W, H - h, W, H, 0, H};
        t->convexe(t, haut, 4, couleur(0, 1)), t->convexe(t, bas, 4, couleur(0, 1));
        if (hud) hud->show(100);
    }
    const float ms = impact && phase == FILM_IMPACT ? (float)(int64_t)(ns - impact) * 1e-6f : -1;
    if (ms >= 0 && ms < 160) {
        const float tout[8] = {0, 0, W, 0, W, H, 0, H};
        t->convexe(t, tout, 4, couleur(0xE6F5FFu, 0.17f * (1 - ms / 160) * (1 - ms / 160)));
    }
}
// Pendant le film, le vaisseau n'écoute pas : ce que le joueur tenait déjà passe tel quel, et sert encore au retour ; ce qu'il presse
// de nouveau n'est pas pour le jeu, sauf la pause et les tirs, et passe le film. bas, neufs : ses boutons ; tirs : ceux-là ne le
// passent pas, et tenus ils tirent dès le retour ; miens : ceux que le mod a déjà pris au jeu.
static void film_boutons(SarPad *p, int film, uint64_t bas, uint64_t neufs, uint64_t tirs, uint64_t miens) {
    static uint64_t avales;   // pressés pendant le film : le jeu ne les voit pas avant qu'ils soient relâchés
    const int quoi = film ? atomic_load(&g_film_avale) : 0;
    const uint64_t pause = 1ull << SAR_PAD_PLUS;
    avales &= bas;
    if (quoi) {
        avales |= neufs & ~(pause | tirs | miens);
        if (quoi == 2 && neufs & ~(pause | tirs)) atomic_store(&g_film_passer, 1);
    }
    p->buttons &= ~avales;
    if (film) p->rx = p->ry = 0, p->buttons &= ~(0xFull << 20);
}
#endif
