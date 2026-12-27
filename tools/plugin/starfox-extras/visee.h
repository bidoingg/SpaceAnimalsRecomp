// visee.h : la visée assistée et le ralenti, sans rien du jeu : des nombres en entrée, des nombres en sortie. Tout ce qui
// lit ou écrit dans le jeu est dans cibles.h et starfox_extras.c ; ce fichier-ci s'essaie seul (essais/).
//
//   - choisir une cible, la garder, passer à la voisine (Verrou) ;
//   - incliner un tir vers elle (flechir, interception) ;
//   - aider le joueur à y mener le vaisseau, seulement là où il pousse déjà le stick (aider) ;
//   - l'y mener sans lui (suivre), ce que le greffon ne fait pas tant que l'on n'en est pas sûr ;
//   - ralentir le jeu, avec une réserve qui se vide et se remplit (Ralenti) ;
//   - montrer au bon endroit, entre deux étapes du jeu, ce qui n'est calculé qu'à chaque étape (Suite).
//
// Repère du monde : x devant, y à gauche, z en haut. Angles en degrés : lacet positif à gauche, tangage positif vers le
// haut. Une étape du jeu dure 1/60 s de temps du jeu, au ralenti aussi.
#ifndef VISEE_H
#define VISEE_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#define DEG 57.29577951f
#define ETAPE (1.0f / 60.0f)

typedef struct { float x, y, z; } V3;
typedef struct { float x, y, z, w; } Q4;

static inline V3 v3(float x, float y, float z) { return (V3){x, y, z}; }
static inline V3 plus(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 moins(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 fois(V3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline float scalaire(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float norme(V3 a) { return sqrtf(scalaire(a, a)); }
static inline V3 vectoriel(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline V3 unitaire(V3 a) {
    const float n = norme(a);
    return n > 1e-6f ? fois(a, 1 / n) : v3(1, 0, 0);
}
static inline int fini(V3 a) { return isfinite(a.x) && isfinite(a.y) && isfinite(a.z); }
static inline float borne(float x, float bas, float haut) { return x < bas ? bas : x > haut ? haut : x; }
static inline float marche(float a, float b, float x) {   // 0 avant a, 1 après b, sans angle entre les deux
    const float t = borne((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
static inline float replier(float a) {   // dans ]-180, 180]
    a = fmodf(a, 360);
    return a > 180 ? a - 360 : a <= -180 ? a + 360 : a;
}
static inline float ecart_angle(V3 a, V3 b) { return acosf(borne(scalaire(unitaire(a), unitaire(b)), -1, 1)) * DEG; }
static inline float lacet_de(V3 d) { return atan2f(d.y, d.x) * DEG; }
static inline float tangage_de(V3 d) { return atan2f(d.z, sqrtf(d.x * d.x + d.y * d.y)) * DEG; }

static inline Q4 q_fois(Q4 a, Q4 b) {
    return (Q4){a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static inline V3 q_tourner(Q4 q, V3 v) {
    const V3 u = v3(q.x, q.y, q.z), t = fois(vectoriel(u, v), 2);
    return plus(v, plus(fois(t, q.w), vectoriel(u, t)));
}
static inline V3 q_avant(Q4 q) { return q_tourner(q, v3(-1, 0, 0)); }   // l'avant d'une entité du jeu est son axe -x

// ------------------------------------------------------------------------------------------------------- choisir une cible

typedef struct { uint64_t rec; int32_t gen, partie; } Cle;   // partie : numéro de la boîte touchée ; -1 : l'ennemi entier
typedef struct {
    Cle cle;
    V3 p;            // où viser
    float rayon;     // pour la taille de la marque
    float malus;     // 0 : une cible comme une autre ; plus haut : on lui en préfère une autre
    int vie;         // ce qu'il en reste, 0 : inconnu
    int ferme;       // rien n'y fait de dégâts pour l'instant (un boss entre deux ouvertures)
    int bombe;       // seules une bombe ou l'explosion d'un tir chargé en font
    int boite;       // la partie visée ; sans « Enemy parts », elle change sans que la cible change
    int grand;       // un boss, qui se cache lui-même : toujours en vue
    int cachee;      // un mur, un pilier, une colline entre elle et le vaisseau
} Candidat;
typedef struct {
    V3 o, d;        // d'où l'on vise, vers où (unitaire)
    float portee;   // au-delà, rien n'est une cible
    float laser;    // jusqu'où portent les lasers ; 0 : inconnu
    int rails;      // 1 : sur un trajet, 0 : en zone ouverte
    int fige;       // looping, demi-tour : l'axe balaie le ciel, la cible n'est pas perdue pour autant
    int morte;      // l'ennemi verrouillé n'existe plus : inutile d'attendre qu'il reparaisse
    int glisse;     // l'Arwing sur ses rails : il va plus de côté que son angle ne le dit
    V3 rail;        // la direction de ces rails
    V3 milieu;      // et où ils passent
    int couloir;    // le jeu retient ce vaisseau au bord d'un couloir
    int large, haute;   // qui est plus large, plus haut ici
    float tourne, monte;   // de combien ils tournent, degrés par seconde
    float vire;     // degrés par seconde dont le nez tourne ; 0 : ce n'est pas lui qui mène
} Axe;
#define VIRE_SOUSMARIN 40.0f
#define TOUR_SOUSMARIN 50.0f   // sa coque, un cylindre arrondi de 25, et un peu plus
#ifndef MINCE
#define MINCE 40.0f
#endif

typedef struct {
    int actif;
    Cle cle;
    V3 p, v;                  // le point visé, sa vitesse (unités par seconde du jeu)
    float rayon, angle, dist; // l'écart avec l'axe, la distance
    int vie, vie_max, ferme, bombe, boite;
    int hors, perdu, mieux;   // étapes de suite : hors du cône ; sans cible ; à côté d'une bien meilleure (automatique)
    int close;                // étapes de suite où rien ne la blesse
    int cachee;               // étapes de suite où quelque chose la cache
    int age;                  // étapes depuis que cette cible est prise
    int depuis;               // étapes depuis que le joueur demande un verrouillage
} Verrou;

enum { V_RIEN, V_PRIS, V_CHANGE, V_LACHE };   // ce qui vient de se passer

static inline int meme_ennemi(Cle a, Cle b) { return a.rec == b.rec && a.gen == b.gen; }
static inline int meme_cle(Cle a, Cle b) { return meme_ennemi(a, b) && a.partie == b.partie; }
#define ZONE 200   // casse : l'aile gauche d'un vaisseau de Star Wolf, puis la droite ; pas des boîtes du jeu
static inline int zone(Cle k) { return k.partie >= ZONE; }

// Le plus près de l'axe d'abord, puis le plus près tout court ; ce que les lasers n'atteignent pas passe après.
static int trop_loin(const Axe *a, const Candidat *c, float l) { return a->laser > 0 && l - c->rayon > a->laser; }
static float note(const Axe *a, const Candidat *c, int neuf) {
    const V3 d = moins(c->p, a->o);
    const float l = norme(d);
    return ecart_angle(d, a->d) / 20.0f + 0.35f * l / a->portee + (trop_loin(a, c, l) ? neuf ? 0.15f : 0.5f : 0) + c->malus;
}
// Un astéroïde se vise, mais n'est pas un ennemi : pris seulement si le joueur le demande, en plein dans le réticule, et
// qu'il n'y a rien d'autre.
static int roche(const Candidat *c) { return c->malus >= 0.5f && !c->ferme; }
// La meilleure cible du cône, -1 : rien. Hors de portée des lasers, un cône étroit : le vaisseau n'irait pas se tourner
// vers ce qu'il ne peut pas toucher. neuf : le joueur vient de le demander, plutôt que le mod qui passe à la suivante.
static int meilleur(const Axe *a, const Candidat *c, int n, float cone, const Cle *seulement, int neuf) {
    int b = -1;
    float s = 1e9f;
    for (int i = 0; i < n; i++) {
        if (seulement && !meme_ennemi(c[i].cle, *seulement)) continue;
        const V3 d = moins(c[i].p, a->o);
        const float l = norme(d), angle = ecart_angle(d, a->d);
        if (c[i].cachee || l > a->portee || angle > (!seulement && cone > 15 && trop_loin(a, &c[i], l) ? 15 : cone)) continue;
        if (roche(&c[i]) && (!neuf || angle > 8)) continue;
        const float k = note(a, &c[i], neuf) + (roche(&c[i]) ? 9 : 0);
        if (k < s) s = k, b = i;
    }
    return b;
}
// La voisine d'un côté (sens : -1 à gauche, 1 à droite) : la suivante de ce côté, et tout au bout, on repart de l'autre
// bord. L'ordre est toujours le même, de gauche à droite : toutes finissent par passer, et un coup de chaque côté ramène à
// la même. Les roches, seulement s'il n'y a rien d'autre.
// qui : 1, parmi les parties de l'ennemi verrouillé ; -1, parmi les autres, sans les roches ; 0, toutes. tour_ : au bout, repartir.
static int voisine_parmi(const Axe *a, const Candidat *c, int n, const Verrou *v, V3 depuis, int sens, float cone, int qui, int tour_) {
    const V3 ici = moins(depuis, a->o);
    const float l0 = lacet_de(ici), t0 = tangage_de(ici);
    for (int roches = 0; roches < (qui < 0 ? 1 : 2); roches++) {
        int pres = -1, loin = -1;
        float cout = 1e9f, tour = 1e9f;
        for (int i = 0; i < n; i++) {
            if (meme_cle(c[i].cle, v->cle) || c[i].ferme || c[i].cachee || roche(&c[i]) != roches) continue;
            if (qui && meme_ennemi(c[i].cle, v->cle) != (qui > 0)) continue;
            const V3 d = moins(c[i].p, a->o);
            if (norme(d) > a->portee || ecart_angle(d, a->d) > cone) continue;
            const float x = (float)sens * (replier(l0 - lacet_de(d)) + 0.01f * (tangage_de(d) - t0));
            if (x > 0 && x < cout) cout = x, pres = i;
            if (x <= 0 && x < tour) tour = x, loin = i;
        }
        if (!tour_) loin = -1;
        if (pres >= 0 || loin >= 0) return pres >= 0 ? pres : loin;
    }
    return -1;
}
static int voisine(const Axe *a, const Candidat *c, int n, const Verrou *v, int sens, float cone) {
    int ailes = zone(v->cle), lui = -1;
    for (int i = 0; i < n; i++)
        if (meme_ennemi(c[i].cle, v->cle)) {
            if (zone(c[i].cle)) ailes = 1;
            else lui = i;
        }
    if (!ailes) return voisine_parmi(a, c, n, v, v->p, sens, cone, 0, 1);
    // Ses ailes ne sont dans la liste que tant qu'il est verrouillé, et tout près de lui : les siennes d'abord. Un autre, plus haut
    // ou plus bas mais du même côté, les cacherait toujours. Puis les autres, dans leur ordre à eux : à partir de son milieu.
    int i = voisine_parmi(a, c, n, v, v->p, sens, cone, 1, 0);
    if (i < 0) i = voisine_parmi(a, c, n, v, lui >= 0 ? c[lui].p : v->p, sens, cone, -1, 1);
    return i >= 0 ? i : voisine_parmi(a, c, n, v, v->p, sens, cone, 0, 1);
}

static void verrou_poser(Verrou *v, const Candidat *c) {
    const int memes = v->actif && meme_cle(v->cle, c->cle);
    if (!memes) *v = (Verrou){.cle = c->cle, .p = c->p, .vie_max = c->vie, .boite = c->boite};
    v->actif = 1, v->hors = v->perdu = v->mieux = 0;
}

// Une étape du jeu. voulu : le joueur demande un verrouillage ; seul : c'est le mod qui le tient à jour de lui-même, et
// il peut changer d'avis ; geste : -1 ou 1, passer à la voisine ; neuf : il vient d'appuyer, et cherche large.
static int verrou_etape(Verrou *v, const Axe *a, const Candidat *c, int n, int voulu, int seul, int geste, int neuf) {
    if (!voulu) {
        const int avant = v->actif;
        *v = (Verrou){0};
        return avant ? V_LACHE : V_RIEN;
    }
    // Ensuite, d'une cible abattue à la suivante, le vaisseau ne doit pas partir loin de lui-même.
    const float cone = seul ? 14.0f : neuf ? (a->rails ? 34.0f : 42.0f) : (a->rails ? 22.0f : 32.0f);
    int fait = V_RIEN;
    if (v->actif) {
        int i = 0;
        while (i < n && !meme_cle(c[i].cle, v->cle)) i++;
        if (i < n) {
            const V3 bond = moins(c[i].p, v->p);
            // une téléportation, une boîte déplacée par un script : pas une vitesse
            const V3 vit = v->age > 0 && norme(bond) < 250 ? fois(bond, 1 / ETAPE) : v3(0, 0, 0);
            const int ailleurs = c[i].boite != v->boite;   // une autre partie du même boss : il va toujours aussi vite
            if (!ailleurs) v->v = v->age > 1 ? plus(fois(v->v, 0.75f), fois(vit, 0.25f)) : vit;
            v->boite = c[i].boite;
            v->p = c[i].p, v->rayon = c[i].rayon, v->vie = c[i].vie, v->ferme = c[i].ferme, v->bombe = c[i].bombe, v->perdu = 0;
            if (ailleurs || v->vie > v->vie_max) v->vie_max = v->vie;
            v->age++;
        } else {
            v->perdu++;
        }
        v->close = v->ferme && !v->perdu ? v->close + 1 : 0;
        v->cachee = i < n && c[i].cachee ? v->cachee + 1 : 0;
        const V3 d = moins(v->p, a->o);
        v->dist = norme(d), v->angle = ecart_angle(d, a->d);
        const int derriere = scalaire(d, a->d) < 0;
        const int dehors = v->angle > (seul ? 20.0f : a->rails ? 47.0f : 70.0f) || v->dist > a->portee * 1.15f;
        v->hors = !dehors ? 0 : v->hors + !a->fige;
        int suivante = -1;
        if (v->perdu) {
            // abattue, ou une partie refermée : d'abord une autre du même ennemi, puis une autre cible
            if (geste) suivante = voisine(a, c, n, v, geste, a->rails ? 44 : 60);
            const int assez = v->perdu >= (a->morte ? 4 : 9);
            if (suivante < 0 && assez) suivante = meilleur(a, c, n, a->rails ? 47 : 70, &v->cle, 0);
            if (suivante < 0 && assez) suivante = meilleur(a, c, n, cone, NULL, 0);
            if (suivante < 0 && v->perdu < 30) return V_RIEN;
            if (suivante < 0) v->actif = 0, fait = V_LACHE;
        } else if (v->close >= 8) {   // (pas à la première étape : une ouverture qui hésite ferait sauter le verrou sans fin)
            suivante = meilleur(a, c, n, a->rails ? 47 : 70, &v->cle, 0);   // une partie vient de s'ouvrir ?
            if (suivante >= 0 && (c[suivante].ferme || meme_cle(c[suivante].cle, v->cle))) suivante = -1;
        }
        if (v->actif && suivante < 0 && ((a->rails && derriere && !a->fige) || v->hors > (seul ? 12 : a->rails ? 21 : 300) || v->cachee > (seul ? 12 : 40))) {
            suivante = meilleur(a, c, n, cone, NULL, 0);
            if (suivante >= 0 && meme_cle(c[suivante].cle, v->cle)) suivante = -1;
            if (suivante < 0) v->actif = 0, fait = V_LACHE;
        }
        if (v->actif && suivante < 0 && geste) suivante = voisine(a, c, n, v, geste, a->rails ? 44 : 60);
        if (v->actif && suivante < 0 && seul && !geste && !v->perdu) {   // le joueur en vise une autre depuis un huitième de seconde
            const int b = meilleur(a, c, n, cone, NULL, 0);
            v->mieux++;
            if (b < 0 || meme_cle(c[b].cle, v->cle)) {
                v->mieux = 0;
            } else {
                const float angle = ecart_angle(moins(c[b].p, a->o), a->d);
                const int dessus = c[b].malus <= c[i].malus && angle < 1.5f && angle < 0.4f * v->angle;   // en plein dessus
                if (!dessus && note(a, &c[b], 0) >= note(a, &c[i], 0) - 0.25f) v->mieux = 0;
            }
            if (v->mieux > 8) suivante = b;
        }
        if (suivante >= 0) {
            verrou_poser(v, &c[suivante]);
            fait = V_CHANGE;
        }
    }
    if (!v->actif) {
        const int b = meilleur(a, c, n, cone, NULL, neuf && !seul);
        if (b < 0) {
            *v = (Verrou){0};
            return fait;
        }
        *v = (Verrou){0};
        verrou_poser(v, &c[b]);
        fait = V_PRIS;
    }
    if (fait == V_PRIS || fait == V_CHANGE) {
        const V3 d = moins(v->p, a->o);
        v->dist = norme(d), v->angle = ecart_angle(d, a->d);
        for (int i = 0; i < n; i++)
            if (meme_cle(c[i].cle, v->cle)) v->rayon = c[i].rayon, v->vie = c[i].vie, v->ferme = c[i].ferme, v->bombe = c[i].bombe;
    }
    return fait;
}
static int verrou_avancer(Verrou *v, const Axe *a, const Candidat *c, int n, int voulu, int seul, int geste) {
    const int depuis = voulu && !seul ? v->depuis + 1 : 0;
    const int fait = verrou_etape(v, a, c, n, voulu, seul, geste, depuis <= 45);
    v->depuis = depuis;
    return fait;
}

// ------------------------------------------------------------------------------------------------------- incliner un tir

#define LASER_VITESSE 14760.0f   // unités par seconde, les trois lasers de l'Arwing et ceux du sous-marin
#define LASER_BOITE 533.0f       // la boîte qui touche va de l'origine du tir à cette distance devant
#define LASER_PORTEE 5300.0f     // au plus court : sur un trajet, l'Arwing, longueur de la boîte comprise

// Où sera la cible quand un tir parti de `de` l'atteindra.
static V3 interception(V3 de, V3 p, V3 v, float vitesse, float boite) {
    V3 q = p;
    for (int i = 0; i < 3; i++) {
        const float t = borne((norme(moins(q, de)) - boite) / vitesse, 0, 1.2f);
        q = plus(p, fois(v, t));
    }
    return q;
}

// Tourne un tir vers `vers` par le plus court chemin, en gardant son roulis. Rend 0, et ne change rien, au-delà de `max`
// degrés : un tir qui part de travers se verrait.
static int flechir(Q4 *q, V3 de, V3 vers, float max, float *angle) {
    const float n = sqrtf(q->x * q->x + q->y * q->y + q->z * q->z + q->w * q->w);
    if (!(n > 0.5f && n < 1.5f)) return 0;
    const Q4 u = {q->x / n, q->y / n, q->z / n, q->w / n};
    const V3 f = unitaire(q_avant(u)), ecart = moins(vers, de);
    if (!fini(ecart) || norme(ecart) < 50) return 0;
    const V3 d = unitaire(ecart);
    *angle = ecart_angle(f, d);
    if (!(*angle <= max)) return 0;
    const V3 x = vectoriel(f, d);
    Q4 arc = {x.x, x.y, x.z, 1 + scalaire(f, d)};
    const float m = sqrtf(arc.x * arc.x + arc.y * arc.y + arc.z * arc.z + arc.w * arc.w);
    arc = (Q4){arc.x / m, arc.y / m, arc.z / m, arc.w / m};
    *q = q_fois(arc, u);
    return 1;
}

// ---------------------------------------------------------------------------------------- mener le vaisseau vers sa cible

enum { ARWING, LANDMASTER, BLUE_MARINE };
typedef struct {
    int genre, libre;                      // libre : zone ouverte (l'Arwing seul)
    V3 pos, axe;                           // l'axe : la ligne du réticule
    float tangage, lacet;                  // du vaisseau par rapport à son trajet
    float rail_tangage, rail_lacet;        // du trajet
    float jx, jy;                          // le stick du joueur, tel que le vaisseau va le lire (-60 à 60)
    int sans;                              // plus de cible : il ne fait que finir un détour, et ne va contre aucun geste
} Vol;
typedef struct { float poids, taux, avant, ax, ay; int connu; } Suivi;   // ax, ay : la dernière correction demandée

// Suivre ce qui vient droit sur soi mène dedans. À l'approche, on demande au vaisseau de passer à côté : les tirs, eux, sont
// inclinés vers la cible. Le côté est choisi une fois : celui où la ligne de vol passe déjà, sinon par-dessus.
typedef struct { float dist, vers; V3 cote; int connu, choisi; } Ecart;
static V3 ecarter(Ecart *e, V3 pos, V3 axe, V3 cible, float rayon, float vitesse) {
    const V3 d = moins(cible, pos);
    const float dist = norme(d);
    if (e->connu && fabsf(e->dist - dist) < 250) e->vers += 0.15f * ((e->dist - dist) / ETAPE - e->vers);
    else e->vers = 0;
    e->connu = 1, e->dist = dist;
    const float reste = e->vers > 200 ? dist / e->vers : 100, k = 1 - marche(1.1f, 2.6f, reste);   // secondes avant de l'atteindre
    if (k <= 0) {
        e->choisi = 0;
        return cible;
    }
    if (!e->choisi) {
        const V3 u = unitaire(d), ligne = moins(fois(axe, scalaire(d, axe)), d), l = moins(ligne, fois(u, scalaire(ligne, u)));
        e->cote = norme(l) > 60 ? unitaire(l) : unitaire(moins(v3(0, 0, 1), fois(u, u.z))), e->choisi = 1;
    }
    // Assez pour une aile et la moitié de la cible ; plus si elle vient aussi vers lui : ils se croisent avant qu'il y soit
    return plus(cible, fois(e->cote, borne(fmaxf(230, rayon + 150) * fmaxf(1, e->vers / fmaxf(vitesse, 100)), 230, 700) * k));
}

// Le stick ne donne pas une vitesse mais un angle par rapport au trajet (40,8 degrés au plus pour l'Arwing) : on demande donc
// l'angle de la cible, et un peu plus tant que le vaisseau n'y est pas. En zone ouverte, le même angle fait aussi virer.
static void stick_pour(int genre, float vl, float vt, float *x, float *y) {
    if (genre == ARWING) *x = -vl / 0.68f, *y = -vt / 0.68f;
    else if (genre == BLUE_MARINE) *x = -vl / 0.70f, *y = -vt / 0.686f;
    else *x = -vl / 61.8f * 60, *y = (5 - vt) / 25 * 60;
}

// Aider le joueur : il pousse vers la cible, et le vaisseau s'y pose. Au repos, ou poussé ailleurs, le stick reste le sien, et
// l'aide n'ajoute ni n'ôte jamais plus que ce qu'il pousse lui-même : elle ne part pas sans lui, ne va pas contre lui, et ne le
// mène nulle part où il n'aille déjà. Poussé bien plus loin qu'elle, le vaisseau s'y arrête un instant, puis passe.
// Une étape. force : 0 à 1. Rend 1 et le stick (-60 à 60) à donner au vaisseau, ou 0 : laisser celui du joueur.
typedef struct { float poids, taux, avant, dx, dy, patience, pose, lent, ox, oy; int connu; } Aide;   // dx, dy : ce qu'elle ajoute
static int aider(Aide *s, const Vol *e, int voulu, V3 cible, float force, float *sx, float *sy) {
    const V3 d = moins(cible, e->pos);
    const float dist = norme(d), lacet = lacet_de(d), tangage = tangage_de(d), pousse = sqrtf(e->jx * e->jx + e->jy * e->jy), m = pousse / 60;
    const float rl = replier(lacet - e->rail_lacet), rt = tangage - e->rail_tangage;
    float el = replier(rl - e->lacet), et = rt - e->tangage;
    if (e->genre == LANDMASTER) el = replier(lacet - lacet_de(e->axe)), et = tangage - tangage_de(e->axe);   // la tourelle
    if (voulu && s->connu) s->taux += 0.12f * (borne(replier(lacet - s->avant) / ETAPE, -60, 60) - s->taux);
    else s->taux = 0;
    s->connu = voulu, s->avant = lacet;

    // tx, ty : le stick qui garde la cible ; bx, by : celui qui y va et s'y pose. ux, uy : le sens où il pousse
    const int ouvert = e->genre == ARWING && e->libre;
    const float ferme = 1 + 3 * force;
    const float vire = ouvert ? s->taux / 1.35f : 0;   // en zone ouverte, ce qu'il faut pour tourner avec elle
    float tx, ty, bx, by, dx = 0, dy = 0;
    stick_pour(e->genre, ouvert ? 2 * el : rl, rt, &tx, &ty);
    stick_pour(e->genre, ouvert ? (2 + ferme) * el + vire : rl + ferme * el, rt + ferme * et, &bx, &by);
    const float bas = e->genre == BLUE_MARINE ? 300 : 500, haut = e->genre == BLUE_MARINE ? 800 : 1500;
    float veut = voulu && isfinite(tx + ty + bx + by) ? marche(bas, haut, dist) : 0;   // de près, l'angle s'emballe
    if (!ouvert) veut *= 1 - marche(46, 60, fabsf(rl));
    s->poids += borne(veut - s->poids, -1 / 8.0f, 1 / 8.0f);
    s->lent += 0.1f * (pousse - s->lent);
    if (voulu && veut > 0 && m > 0.03f) {
        const float ux = e->jx / pousse, uy = e->jy / pousse, vers = tx * ux + ty * uy, loin = sqrtf(tx * tx + ty * ty);
        const float cote = fabsf(tx * uy - ty * ux);   // 6 unités font 4 degrés
        // Pousse-t-il vers elle ? Par la direction, ou, près du milieu, par ce qu'il reste sur le côté.
        const float a = loin > 1 ? e->genre == LANDMASTER ? marche(0.55f, 0.85f, vers / loin) : marche(0.8f, 0.95f, vers / loin) : 0, b = 1 - marche(6, 15, cote);
        const float accord = marche(-8, -1, vers) * (a > b ? a : b);
        const float ex = borne(bx, -60, 60) - e->jx, ey = borne(by, -60, 60) - e->jy, long_ = ex * ux + ey * uy;
        // Bien plus que ce qu'il faut pour la garder, c'est qu'il va plus loin : il s'arrête un instant sur la cible où il
        // arrive, de quoi relâcher un peu, puis il passe. D'une cible déjà devant lui, il part sans être retenu ; posé sur elle
        // depuis un moment, aussi, dès qu'il pousse plus. S'il pousse peu mais toujours du même côté, il part aussi : ox, oy est
        // la moyenne de ce qu'il pousse de trop, presque nulle quand il corrige d'un côté puis de l'autre.
        const float reste = -(el * ux + et * uy), trop = pousse - vers + vire / 0.68f * ux;   // reste : degrés à tourner dans ce sens
        const float px = ux - tx / pousse, py = uy - ty / pousse, pn = fmaxf(1, sqrtf(px * px + py * py));
        s->ox += ETAPE / 0.3f * (px / pn - s->ox), s->oy += ETAPE / 0.3f * (py / pn - s->oy);
        const float exces = fmaxf(ouvert ? 0 : marche(0.6f, 0.8f, s->ox * ux + s->oy * uy), marche(12, 26, trop));
        s->pose = fabsf(reste) < 3 ? s->pose + ETAPE : 0;
        if (reste > 6) s->patience = fmaxf(s->patience, 0.4f * marche(4, 14, reste));
        else if (reste < -6 || (s->pose > 0.5f && pousse - s->lent > 6)) s->patience = 0;
        else s->patience = fmaxf(0, s->patience - ETAPE * exces);
        const float tient = fmaxf(1 - exces, borne(s->patience / 0.15f, 0, 1));
        dx = accord * ((long_ < 0 ? tient : 1) * long_ * ux + tient * (ex - long_ * ux));
        dy = accord * ((long_ < 0 ? tient : 1) * long_ * uy + tient * (ey - long_ * uy));
    } else s->patience = s->pose = s->ox = s->oy = 0;
    s->dx += borne(dx * s->poids - s->dx, -9, 9), s->dy += borne(dy * s->poids - s->dy, -9, 9);   // sans à-coup
    const float part = borne(force * 1.5f, 0, 1) * pousse, n = sqrtf(s->dx * s->dx + s->dy * s->dy);
    if (!(n <= part)) s->dx = n > 0 ? s->dx * part / n : 0, s->dy = n > 0 ? s->dy * part / n : 0;   // jamais plus que sa poussée
    if (!isfinite(s->dx + s->dy)) s->dx = s->dy = 0;
    if (s->dx == 0 && s->dy == 0) return 0;
    *sx = borne(e->jx + s->dx, -60, 60), *sy = borne(e->jy + s->dy, -60, 60);
    return 1;
}

// Le mener sans lui. Même chose en retour.
static int suivre(Suivi *s, const Vol *e, int voulu, V3 cible, float force, float *sx, float *sy) {
    const V3 d = moins(cible, e->pos);
    const float dist = norme(d), lacet = lacet_de(d), tangage = tangage_de(d);
    const float rl = replier(lacet - e->rail_lacet), rt = tangage - e->rail_tangage;
    float el = replier(rl - e->lacet), et = rt - e->tangage;
    if (e->genre == LANDMASTER) el = replier(lacet - lacet_de(e->axe)), et = tangage - tangage_de(e->axe);   // la tourelle
    if (voulu && s->connu) {
        const float t = borne(replier(lacet - s->avant) / ETAPE, -60, 60);   // la cible traverse : l'anticiper
        s->taux += 0.12f * (t - s->taux);
    } else {
        s->taux = 0;
    }
    s->connu = voulu, s->avant = lacet;

    // La force règle à la fois la fermeté, jusqu'où va le stick et, tout en bas de l'échelle, la part laissée au joueur.
    const float ferme = 1 + 3 * force, plafond = fminf(60, 24 + 60 * force);
    float vl, vt;   // angles voulus
    if (e->genre == ARWING && e->libre) vl = (2 + ferme) * el + s->taux / 1.35f, vt = rt + ferme * et;
    else vl = rl + ferme * el, vt = rt + ferme * et;
    float ax, ay;
    stick_pour(e->genre, vl, vt, &ax, &ay);
    ax = borne(ax, -plafond, plafond), ay = borne(ay, -plafond, plafond);
    if (voulu) {
        if (s->poids > 0) ax = borne(ax, s->ax - 15, s->ax + 15), ay = borne(ay, s->ay - 15, s->ay + 15);   // d'un bord à l'autre en 8 étapes, comme un pouce
        s->ax = ax, s->ay = ay;
    } else ax = s->ax, ay = s->ay;   // plus de cible : la correction s'efface, sans viser un point qui n'existe plus

    // De près, l'angle s'emballe. Le sous-marin va trois fois moins vite : il a encore le temps de passer à côté.
    const float bas = e->genre == BLUE_MARINE ? 300 : 500, haut = e->genre == BLUE_MARINE ? 800 : 1500;
    float veut = voulu && isfinite(ax) && isfinite(ay) ? borne(force * 1.7f, 0, 1) * marche(bas, haut, dist) : 0;
    if (!e->libre || e->genre != ARWING) veut *= 1 - marche(46, 60, fabsf(rl));
    s->poids += borne(veut - s->poids, -1 / 8.0f, 1 / 16.0f);
    if (s->poids <= 0.001f) {
        s->poids = 0;
        return 0;
    }
    // Le joueur garde la main : le suivi s'ajoute à son stick, et s'efface à mesure qu'il pousse, sauf vers la cible.
    const float tenu = sqrtf(e->jx * e->jx + e->jy * e->jy) / 60;
    float accord = 0;
    const float err = sqrtf(el * el + et * et);
    if (voulu && tenu > 0.05f && err > 0.5f) {
        const float cx = -el / err, cy = -et / err;   // le sens du stick qui rapproche
        accord = marche(0.2f, 0.8f, (e->jx * cx + e->jy * cy) / (tenu * 60)) * marche(1.5f, 6, err);
    }
    const float libre = 1 - marche(0.15f, 0.65f, tenu), w = s->poids * (accord > libre ? accord : libre);
    // Plus de cible : là où il pousse, même à peine, rien ne va contre lui.
    const float wx = w * (e->sans && ax * e->jx < 0 ? 1 - marche(0.05f, 0.2f, fabsf(e->jx) / 60) : 1);
    const float wy = w * (e->sans && ay * e->jy < 0 ? 1 - marche(0.05f, 0.2f, fabsf(e->jy) / 60) : 1);
    *sx = borne(e->jx + wx * ax, -60, 60);
    *sy = borne(e->jy + wy * ay, -60, 60);
    return 1;
}

// ------------------------------------------------------------------------------------------------------------- la voie libre

// Suivre une cible ne doit jamais mener dans une mine, un astéroïde, un débris : chacun est une boîte ou une boule, qui bouge.
typedef struct { V3 p, demi, v; Q4 q; int rond; } Bloc;   // son centre, sa demi-taille dans son repère q, sa vitesse (unités par seconde) ; une boule de rayon demi.x ?
#define LARGEUR 100.0f                          // du vaisseau, de son centre au bout d'une aile, et un peu plus

// Le vaisseau, parti de `de` tout droit vers `a` en `duree` secondes, passe-t-il dans ce bloc ? Rend quand, de 0 à 1 ; 2 : non.
static float heurte(const Bloc *b, V3 de, V3 a, float duree) {
    const Q4 inverse = {-b->q.x, -b->q.y, -b->q.z, b->q.w};
    const V3 o = q_tourner(inverse, moins(de, b->p)), d = q_tourner(inverse, moins(moins(a, de), fois(b->v, duree)));
    if (b->rond) {   // |o + t d| = r
        const float r = b->demi.x + LARGEUR, a2 = scalaire(d, d), k = scalaire(o, d), h = k * k - a2 * (scalaire(o, o) - r * r);
        if (scalaire(o, o) < r * r) return k < 0 ? 0 : 2;
        if (a2 < 1e-6f || k >= 0 || h < 0) return 2;
        const float t = (-k - sqrtf(h)) / a2;
        return t <= 1 ? t : 2;
    }
    const float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z}, m[3] = {b->demi.x + LARGEUR, b->demi.y + LARGEUR, b->demi.z + LARGEUR};
    float t0 = 0, t1 = 1;
    int dedans = 1;
    for (int i = 0; i < 3; i++) {
        dedans = dedans && fabsf(oo[i]) < m[i];
        if (fabsf(dd[i]) < 1e-4f) {
            if (fabsf(oo[i]) >= m[i]) return 2;
            continue;
        }
        const float u = (-m[i] - oo[i]) / dd[i], w = (m[i] - oo[i]) / dd[i];
        t0 = fmaxf(t0, fminf(u, w)), t1 = fminf(t1, fmaxf(u, w));
    }
    if (dedans) {   // déjà contre lui : s'éloigne-t-il de la face la plus proche ?
        int f = 0;
        for (int i = 1; i < 3; i++)
            if (m[i] - fabsf(oo[i]) < m[f] - fabsf(oo[f])) f = i;
        return oo[f] * dd[f] < 0 ? 0 : 2;
    }
    return t0 <= t1 ? t0 : 2;
}
static inline V3 vers(float lacet, float tangage) {   // l'inverse de lacet_de et tangage_de
    return v3(cosf(tangage / DEG) * cosf(lacet / DEG), cosf(tangage / DEG) * sinf(lacet / DEG), sinf(tangage / DEG));
}
// Les détours essayés quand la voie est prise, en degrés à côté de la cible
static const float kDetours[][2] = {{6, 0}, {-6, 0}, {0, 6}, {0, -6}, {12, 0}, {-12, 0}, {0, 12}, {9, 9}, {-9, 9}, {0, -12}, {18, 0}, {-18, 0}, {0, 18}, {14, 14}, {-14, 14}, {26, 0}, {-26, 0}, {0, 26}, {0, -20}, {34, 0}, {-34, 0}, {42, 0}, {-42, 0}, {0, 34}, {0, -32},
    {6, 6}, {-6, 6}, {6, -6}, {-6, -6}, {12, 6}, {-12, 6}, {12, -6}, {-12, -6}, {20, 10}, {-20, 10}, {18, -12}, {-18, -12}, {6, 14}, {-6, 14}};   // au plus 64
enum { DETOURS = sizeof kDetours / sizeof *kDetours };
typedef struct {
    int barre;       // étapes : quelque chose est sur la voie de la cible, ou vient de l'être ; le vaisseau ne la suit plus
    int detour;      // il passe à côté : lequel, plus un ; 0 : aucun ne convient, il attend
    V3 sens;         // et par où, alors
    V3 ecart;        // ce que l'on ajoute au point visé, pour ne pas foncer dans la cible : vérifié avec la voie
} Voie;

// ------------------------------------------------------------------------------------------------------------ le ralenti

#define RESERVE_MIN 0.25f   // de quoi commencer : une seconde ; en dessous, la réserve est rouge
typedef struct {
    float vitesse;    // celle du jeu au ralenti
    float duree;      // ce que dure une réserve pleine, en secondes réelles ; 0 : sans fin
    float recharge;   // ce qu'il faut pour la remplir sans rien toucher, en secondes
} ReglageRalenti;
typedef struct {
    float f;         // la vitesse du jeu en ce moment, 1 : normale
    float reserve;   // 0 à 1
    float repos;     // secondes avant que la réserve se remplisse
    float gagne;     // ce que les coups au but ont rapporté et qui n'y est pas encore versé
    int actif;
} Ralenti;

enum { D_RIEN, D_ENTRER, D_SORTIR };
// `dt` secondes réelles ont passé. permis : le joueur vole ; sinon retour immédiat à la vitesse normale. Rend 1 s'il
// vient de commencer, -1 s'il vient de finir, 0 sinon.
static int ralenti_avancer(Ralenti *r, const ReglageRalenti *k, float dt, int permis, int demande, float gain) {
    const int avant = r->actif, sans_fin = k->duree <= 0;
    dt = borne(dt, 0, 0.25f);
    // Au ralenti, les coups au but ne rendent jamais plus de la moitié de ce qui part : la durée choisie garde un sens, et
    // le reste est versé après.
    r->gagne = borne(r->gagne + gain * (r->actif ? 0.5f : 1.0f), 0, 0.5f);
    const float verse = fminf(r->gagne, r->actif && !sans_fin ? 0.5f * dt / k->duree : dt);
    r->gagne -= verse, r->reserve = borne(r->reserve + verse, 0, 1);
    if (!permis) r->actif = 0;
    else if (demande == D_SORTIR) r->actif = 0;
    else if (demande == D_ENTRER && (sans_fin || r->reserve >= RESERVE_MIN)) r->actif = 1;
    if (r->actif && !sans_fin) {
        r->reserve -= dt / k->duree, r->repos = 1.0f;
        if (r->reserve <= 0) r->reserve = 0, r->actif = 0;
    } else if (!r->actif) {
        if (r->repos > 0) r->repos -= dt;
        else if (permis) r->reserve = borne(r->reserve + dt / k->recharge, 0, 1);
    }
    if (sans_fin) r->reserve = 1;
    const float cible = r->actif ? borne(k->vitesse, 0.1f, 1) : 1;
    // La même proportion à chaque instant : 0,25 s pour entrer, un peu moins pour sortir. Un saut se verrait : l'image a
    // une étape du jeu de retard, et une étape change alors de durée d'un coup.
    r->f *= powf(cible / r->f, 1 - expf(-dt / (r->actif ? 0.080f : 0.060f)));
    if (!permis || fabsf(r->f / cible - 1) < 0.01f) r->f = cible;
    return r->actif - avant;
}

// --------------------------------------------------------------------------------------------- entre deux étapes du jeu

// Les scripts passent 60 fois par seconde, moins au ralenti ; l'écran montre 60 à 165 images par seconde, chacune entre
// deux états du jeu et en retard sur lui : d'une étape (le moteur dessine l'instant d'avant), plus le temps de fabriquer
// l'image. Une marque doit faire de même, ou elle tremble et devance sa cible.
typedef struct {
    float x, y, r;         // de 0 à 1 dans l'image ; r en fraction de sa hauteur
    float ax, ay;          // hors de l'image : par où (unitaire, y vers le bas)
    int dedans;
    uint32_t qui;          // change avec la cible : on ne glisse pas de l'une à l'autre
} Endroit;
typedef struct { uint64_t t0, t1; Endroit a, b; } Suite;   // les deux dernières étapes : quand (ns), où

// ns entre une étape du jeu et la première image qui la montre, étape de retard déduite
static int64_t g_retard_image = 16000000;

static void suite_ajouter(Suite *s, uint64_t t, const Endroit *e) {
    s->t0 = s->t1, s->a = s->b, s->t1 = t, s->b = *e;
}
// Ce qui est calculé dans une étape décrit l'état d'avant elle, celui que l'image montre quand l'étape finit, au temps de
// fabrication près. Ensuite l'image avance vers l'état suivant, encore inconnu : prolongé, une étape au plus.
static Endroit suite_lire(const Suite *s, uint64_t t) {
    const uint64_t pas = s->t1 - s->t0;
    if (!s->t0 || pas == 0 || pas > 250000000u || s->a.qui != s->b.qui || s->a.dedans != s->b.dedans) return s->b;
    const float k = 1 + borne((float)((int64_t)(t - s->t1) - g_retard_image) / (float)pas, -1, 1);
    Endroit e = s->b;
    e.x = s->a.x + (s->b.x - s->a.x) * k, e.y = s->a.y + (s->b.y - s->a.y) * k;
    e.r = s->a.r + (s->b.r - s->a.r) * (k < 1 ? k : 1);
    e.ax = s->a.ax + (s->b.ax - s->a.ax) * k, e.ay = s->a.ay + (s->b.ay - s->a.ay) * k;
    return e;
}
#endif
