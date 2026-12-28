// casse.h : les parties qui cassent. Sur l'ennemi que le joueur a verrouillé, ce qui le tue est en rouge, ce qui l'affaiblit en
// jaune ; la partie choisie (stick droit) décide de ce que font les tirs. Inclus une fois, par starfox_extras.c, en dernier.
//
//   - Star Wolf (le script « wolf ») n'a qu'une boîte de collision, qui ne dit pas où le tir a touché. Ses ailes et ses réacteurs
//     sont donc des parties à nous : un coup au but compte pour celle que le joueur a choisie. Une aile cassée fume, le vaisseau
//     vire moins vite et ne fait plus ni tonneau ni looping ; aux réacteurs, un tir fait plus de dégâts.
//   - Un boss a déjà ses parties (cibles.h) : seules leurs marques sont ajoutées, rien n'est changé à ses points de vie.
//
// Trois moments, chacun sur le fil qui l'appelle :
//   - casse_zones() et casse_montrer(), dans viser() (combat.h) : les ailes que l'on peut choisir, et où sont les marques ;
//   - sur_loup(), à chaque étape de chaque vaisseau de ce script, parfois plusieurs à la fois : ce que fait une aile cassée ;
//   - casse_dessiner(), à chaque image.
//
// Le coup qui abat reste celui du jeu : on ne lui prend jamais son dernier point de vie, ses points et ses scènes suivent.
#ifndef CASSE_H
#define CASSE_H

#define TYPE_LOUP 0xc88328b9u      // wolf ; p_no 4 à 7 : l'équipe Star Wolf (les autres : Bill, Katt, des missiles...)
#define TYPE_TRAINEE 0x2adc600cu   // enemy_smoke_trail
#define NOM_TRAINEE 0xc1072bb      // « enemy_smoke_trail.vscript »
#define TRAINEES_MAX 256           // ce que tient la liste des fumées : chaque vaisseau abattu en a une tant qu'il tombe
#define AILE_Y 36.0f               // où viser une aile : son bout est à 64, mais la boîte de collision s'arrête à 40
#define ETAT_VIDE 11               // aucun état du script ne porte ce numéro : ce tour-là, il ne décide de rien

static const float kCote[2] = {-1, 1};   // l'avant d'une entité est -x, sa droite +y : l'aile gauche, puis la droite
static int g_loup_sur, g_fumee_sure;     // les fonctions du jeu qu'il y faut sont bien là

enum { FUMEE_RIEN, FUMEE_DEMANDEE, FUMEE_CHERCHEE, FUMEE_TENUE, FUMEE_PERDUE };
typedef struct {
    Cle cle;
    uint64_t vu;             // la dernière fois (ns)
    int vie;                 // la sienne, à ce moment
    int coups[2];            // reçus par chaque aile
    int cassees;             // un bit par aile
    uint64_t quand[2];       // et depuis quand (ns)
    struct { int etat, essais, fois; Cle cle; } fumee[2];   // fois : combien demandées
} Blesse;
static Blesse g_blesses[8];   // sous g_mx ; ils ne sont jamais plus de quatre

static int blesse_lire(Cle k, Blesse *b) {
    int oui = 0;
    prendre();
    for (int i = 0; i < 8 && !oui; i++)
        if (g_blesses[i].vu && meme_ennemi(g_blesses[i].cle, k)) *b = g_blesses[i], oui = 1;
    rendre();
    if (!oui) *b = (Blesse){.cle = {k.rec, k.gen, -1}};
    return oui;
}
static void blesse_poser(const Blesse *b) {
    prendre();
    int j = 0;
    for (int i = 0; i < 8; i++) {   // la sienne, ou la plus vieille
        if (g_blesses[i].vu && meme_ennemi(g_blesses[i].cle, b->cle)) { j = i; break; }
        if (g_blesses[i].vu < g_blesses[j].vu) j = i;
    }
    g_blesses[j] = *b;
    rendre();
}
static int coups_qu_il_faut(void) { return reglage(R_AILE) < 1 ? 1 : reglage(R_AILE); }

// Les parties se montrent-elles ? Au ralenti seulement, ou tout le temps.
static int casse_montree(void) {
    Montre m;
    if (reglage(R_CASSE) != 1) return reglage(R_CASSE);
    LIRE(m, g_montre);
    return m.actif;
}

// ------------------------------------------------------------------------------------------------------ choisir une partie

// Appelée par recenser() pour chaque vaisseau de ce script. L'ennemi entier (k), déjà noté, tient lieu de réacteurs : c'est lui
// que l'on verrouille d'abord. Une aile choisie le reste quand le ralenti finit, mais pas quand le mod verrouille de lui-même : les
// tirs ne comptent alors pour aucune.
static void casse_zones(SarCpu *c, uint64_t vm, Releve *r, uint64_t entite, const Candidat *k, float hauteur, int p_no) {
    if (!reglage(R_CASSE) || !g_loup_sur || p_no < 4 || p_no > 7 || (reglage(R_VERROU) == 3 && !atomic_load(&g_verrou_tenu))) return;
    const int montree = casse_montree();
    Blesse b;
    blesse_lire(k->cle, &b);
    for (int i = 0; i < 2; i++) {
        Candidat z = *k;
        float t;
        z.cle.partie = z.boite = ZONE + i;
        if (b.cassees >> i & 1 || (!montree && !meme_cle(z.cle, r->garde->cle))) continue;
        z.malus += 0.15f, z.rayon = 34, z.vie = coups_qu_il_faut() - b.coups[i];
        if (z.vie < 1) z.vie = 1;   // le réglage vient de baisser : au prochain coup
        if (!placer(c, vm, entite, v3(10, kCote[i] * AILE_Y, 0), &z.p, &t)) continue;
        z.p.z += hauteur;
        noter(r, z);
    }
}

// L'aile choisie n'est plus dans la liste (cassée, ou le bouton lâché) : le verrou passe au vaisseau dans la même étape. Il ne faut pas
// qu'il soit « perdu » un moment : les tirs partiraient droit, et le jeu oublierait la cible d'un tir chargé.
static void casse_verrou(Verrou *v, const Candidat *k, int n) {
    if (!v->actif || !zone(v->cle)) return;
    for (int i = 0; i < n; i++)
        if (meme_cle(k[i].cle, v->cle)) return;
    v->cle.partie = -1;
}

// Ce qui tue un boss, plutôt que ce qui l'affaiblit : ce qui porte sa propre vie, dans parties(). La même boîte en porte parfois une
// autre dans une phase d'avant.
static int est_le_coeur(uint64_t o, int x, int partie) {
    switch (x) {
    case X_GRANGA: case X_GORGON: return partie == 0;
    case X_SPYBORG: return partie == 0 && lire_i(o + 0x3d4) == 2;
    case X_SHOGUN: return partie == 1;
    case X_SOUCOUPE: return partie >= 4;
    case X_GOLEMECH: return partie == 27 && lire_i(o + 0x5c) >= 2;
    case X_ANDROSS: return partie < 2 && lire_i(o + 0x3e0) < 0 && lire_i(o + 0x3e4) < 0;   // les yeux, une fois les mains (2 et 3) détruites
    case X_SARUMARINE: return partie == 2 || partie == 5;
    case X_GORAS: return partie == 85;
    case X_VULCAIN: return partie == 8;
    case X_BACOON: return partie == 18;
    case X_CREUSEUR: case X_BOLSE: case X_CERVEAU: case X_LOCOMOTIVE: return 1;
    case X_PORTEUR: return 1;                     // la coque, quand ses soutes sont détruites
    default: return 0;                            // ses soutes (X_RIEN), les wagons
    }
}

enum { MARQUE_AILE, MARQUE_MOTEURS, MARQUE_POINT, MARQUE_LAME };   // vrille : MARQUE_LAME, l'aile d'un chasseur ordinaire
typedef struct {
    uint8_t genre, rouge, choisie, vue;   // vue : à dessiner
    uint64_t cassee;   // depuis quand (ns) : un éclat, puis plus rien
    Suite s[3];        // l'aile : à la coque, puis ses deux bouts ; les réacteurs : deux ; un point : un seul ; une lame : à la coque, puis son bout
} Marque;
#define MARQUES_MAX (PARTIES_MAX + 4)
typedef struct { uint64_t ns, depuis; uint32_t qui; int n; Marque m[MARQUES_MAX]; } Marques;
static Marques g_marques;   // sous g_mx
#define ECLAT 420000000ull  // ns
#define LARGEUR_MIN 58.0f    // un vaisseau lointain garde des marques larges de tant de points (d'une image haute de 1080)

static uint32_t empreinte_entiere(Cle k) { return empreinte((Cle){k.rec, k.gen, -1}); }

// Un point du vaisseau, donné dans ses axes ; r : une unité du monde, là, en fraction de la hauteur de l'image
typedef struct { V3 p, s; Q4 q; float r; } Coque;
static int montrer_point(SarCpu *c, uint64_t vm, const Coque *k, V3 ou, float taille, uint32_t qui, uint64_t ns, Suite *s) {
    float e[3];
    const int dedans = projeter(c, vm, plus(k->p, q_tourner(k->q, v3(k->s.x * ou.x, k->s.y * ou.y, k->s.z * ou.z))), e);
    const Endroit x = {.x = e[0], .y = e[1], .r = taille * k->r, .dedans = dedans, .qui = qui};
    suite_ajouter(s, ns, &x);
    return dedans;
}
static int vrille_montrer(SarCpu *c, uint64_t vm, uint64_t vaisseau, const Axe *a, const Verrou *v, uint64_t o, const Candidat *k, int n, uint32_t qui, uint64_t ns, Marque *m);   // vrille.h
// À chaque étape où une cible est verrouillée, une fois qu'elle est choisie. k, n : ce que recenser() a trouvé.
static void casse_montrer(SarCpu *c, uint64_t vm, uint64_t vaisseau, const Axe *a, const Verrou *v, int seul, const Candidat *k, int n, uint64_t ns) {
    static Marques m;
    const uint32_t qui = empreinte_entiere(v->cle);
    const uint64_t o = reglage(R_CASSE) && v->actif && !seul ? objet_de(v->cle.rec, v->cle.gen) : 0;
    const int montree = o && casse_montree(), avant = m.qui == qui ? m.n : 0;
    m.n = 0;
    if (o && lire_u(lire64(o) + 0x30) == TYPE_LOUP) {
        const uint64_t ent = entite_de(v->cle.rec);
        const int p_no = lire_i(o + 0x344);
        Blesse b;
        Coque q;
        blesse_lire(v->cle, &b);
        const int vit = lire_i(o + 0x3c) == 2 && lire_o(o + 0xf4) & 1 && !(lire_o(o + 0x51d) & 1);   // comme recenser() : abattu, il n'a plus de marques
        const int eclat = (b.quand[0] && ns - b.quand[0] < ECLAT) || (b.quand[1] && ns - b.quand[1] < ECLAT);
        if (g_loup_sur && vit && p_no >= 4 && p_no <= 7 && (montree || eclat) && ent && repere(c, vm, ent, &q.p, &q.q, &q.s)) {
            const Endroit e = montrer(c, vm, vaisseau, &(Verrou){.cle = v->cle, .p = q.p, .rayon = 40}, a);
            q.r = e.r / 40;
            if (e.dedans) {
                for (int i = 0; i < 2; i++) {
                    Marque *x = &m.m[i];   // toujours la même place : ses suites ne sautent pas
                    static const V3 bouts[3] = {{10, 13, 0}, {7.2f, 64, 28}, {7.2f, 64, -28}};
                    x->genre = MARQUE_AILE, x->rouge = 0, x->choisie = v->cle.partie == ZONE + i, x->cassee = b.cassees >> i & 1 ? b.quand[i] : 0;
                    x->vue = montree || x->cassee;
                    for (int j = 0; j < 3; j++) montrer_point(c, vm, &q, v3(bouts[j].x, kCote[i] * bouts[j].y, bouts[j].z), 5, qui, ns, &x->s[j]);
                }
                Marque *x = &m.m[2];
                x->genre = MARQUE_MOTEURS, x->rouge = 1, x->choisie = v->cle.partie < 0, x->cassee = 0, x->vue = 1;
                for (int j = 0; j < 2; j++) montrer_point(c, vm, &q, v3(59.16f, 0, j ? -13.7f : 13.7f), 9, qui, ns, &x->s[j]);
                m.n = montree ? 3 : 2;
            }
        }
    } else if (montree) {
        const int x = espece(lire64(o));
        for (int i = 0; i < n && m.n < MARQUES_MAX; i++) {
            // Les soutes du porteur sont des ennemis à part, d'aucune espèce : les trois ensemble
            const uint64_t lui = x == X_RIEN && k[i].grand ? objet_de(k[i].cle.rec, k[i].cle.gen) : 0;
            if (!(lui && espece(lire64(lui)) == X_RIEN) && !meme_ennemi(k[i].cle, v->cle)) continue;
            if (k[i].ferme || (k[i].cle.partie < 0 && x != X_PORTEUR) || (x < X_WAGON && !k[i].grand)) continue;
            const Endroit e = montrer(c, vm, vaisseau, &(Verrou){.cle = k[i].cle, .p = k[i].p, .rayon = k[i].rayon}, a);
            if (!e.dedans) continue;
            Marque *q = &m.m[m.n++];
            q->genre = MARQUE_POINT, q->rouge = (uint8_t)est_le_coeur(o, x, k[i].boite), q->choisie = meme_cle(k[i].cle, v->cle), q->cassee = 0, q->vue = 1;
            suite_ajouter(&q->s[0], ns, &e);
        }
    }
    if (montree && !m.n) m.n = vrille_montrer(c, vm, vaisseau, a, v, o, k, n, qui, ns, m.m);   // vrille : les ailes d'un chasseur ordinaire
    if (g_trace && !avant && m.n) api->log("breakable parts: %d shown on %.40s, player %d, part %d picked", m.n, nom_type(lire64(o)), lire_i(o + 0x344), v->cle.partie);
    if (!avant) m.depuis = ns;
    m.ns = ns, m.qui = qui;
    PUBLIER(g_marques, m);
}

// ------------------------------------------------------------------------------------------------------- ce que fait le jeu

static void ecrire_i(SarCpu *c, uint64_t vm, const Valeur *lui, int p, int32_t n) {
    const Valeur v = valeur(1, &n, sizeof n);
    ecrire(c, vm, lui, p, &v);
}
static void ecrire_f(SarCpu *c, uint64_t vm, const Valeur *lui, int p, float x) {
    const Valeur v = valeur(4, &x, sizeof x);
    ecrire(c, vm, lui, p, &v);
}
static Valeur valeur_composant(Cle k) {
    const struct { uint64_t rec; int32_t gen; } r = {k.rec, k.gen};
    return valeur(0x12, &r, 12);
}

// Avant son étape : ce qui déclenche un tonneau ou un looping. Une figure commencée se finit ; un demi-tour (8), que le script
// demande pour revenir vers le combat, reste permis. Rend 1 si son état lui a été caché : à lui rendre après.
static int retenir(SarCpu *c, uint64_t vm, uint64_t moi, const Valeur *lui, uint64_t fiche, int etat) {
    if (lire_i(moi + 0x32c) < 3) ecrire_i(c, vm, lui, P_TEMPS1, 3);                // à 0, il fait un écart en tonneau, même pendant un demi-tour
    if (etat > 6) return 0;
    if (lire_i(moi + 0x4fc)) ecrire_i(c, vm, lui, P_FAISCEAU, 0);                  // un tir arrive : il l'esquive
    const int figure = lire_i(moi + 0x4f8);
    if (figure == 7 || figure == 10) ecrire_i(c, vm, lui, P_FIGURE, 0);
    // Le verrou du jeu est sur lui : tous les 32 pas du compteur, il décide et roule dans la même étape
    const uint64_t joueur = objet_lie(c, vm, moi, 0x128, NULL), aide = objet_lie(c, vm, moi, 0x188, NULL);
    if (!joueur || !aide || lire_o(joueur + 0xf8) != 0x12 || lire64(joueur + 0xe8) != fiche || ((lire_i(aide + 0x94) + 1) & 31) > 1) return 0;
    ecrire_i(c, vm, lui, P_ETAT, ETAT_VIDE);
    return 1;
}

// La fumée que le jeu laisse derrière un vaisseau abattu suit le milieu du vaisseau (transf : la fiche de son transform). Celle-là,
// mais pas `sauf` : on la lui reprend. Rend 1 si elle est à nous (*k) ; *n : combien le jeu en a, TRAINEES_MAX s'il en a plus que la
// liste n'en tient (celle-là n'y est alors peut-être pas). (Aussi pour vrille.h.)
static int fumee_prendre(SarCpu *c, uint64_t vm, uint64_t transf, uint64_t sauf, Cle *k, int *n) {
    uint64_t f[TRAINEES_MAX];
    *n = requete(c, vm, TYPE_TRAINEE, NOM_TRAINEE, 0, f, TRAINEES_MAX);
    for (int j = 0; j < *n; j++) {
        if (!bonne(f[j]) || f[j] == sauf) continue;
        const Cle x = {f[j], lire_i(f[j] + 0x40), -1};
        const uint64_t o = objet_de(x.rec, x.gen);
        if (!est_type(o, TYPE_TRAINEE) || lire_o(o + 0x50) != 0x12 || lire64(o + 0x40) != transf) continue;
        const Valeur lui = valeur_composant(x), personne = valeur_cible(NULL);
        ecrire(c, vm, &lui, P_SUIT, &personne);
        *k = x;
        return 1;
    }
    return 0;
}
// Et on la tient à cet endroit du vaisseau, donné dans ses axes. Rend 0 si elle n'est plus là. Lâchée, elle s'éteint d'elle-même
// après 1,4 s.
static int fumee_tenir(SarCpu *c, uint64_t vm, uint64_t entite, Cle k, V3 ou) {
    const uint64_t o = objet_de(k.rec, k.gen);
    Valeur place;
    V3 p;
    float t;
    if (!o) return 0;
    if (!lien(c, vm, o, 0x58, &place) || !placer(c, vm, entite, ou, &p, &t)) return 1;
    const Valeur la = valeur(6, &p, sizeof p), elle = valeur_composant(k);
    ecrire(c, vm, &place, P_POSITION, &la);
    ecrire_f(c, vm, &elle, P_MINUTERIE, 0);
    return 1;
}
// La fumée d'une aile cassée : celle-là, demandée au jeu pour ce vaisseau, et tenue au bout de l'aile.
static void fumer(SarCpu *c, uint64_t vm, uint64_t moi, uint64_t entite, Blesse *b) {
    uint64_t transf = 0;
    if (!g_fumee_sure || !objet_lie(c, vm, moi, 0xf8, &transf)) return;
    for (int i = 0; i < 2; i++) {
        if (!(b->cassees >> i & 1)) continue;
        if (b->fumee[i].etat == FUMEE_DEMANDEE) {
            uint64_t mot = vm;   // les fonctions des scripts : l'adresse d'un mot qui contient la machine
            Valeur rien;
            c->x[8] = (uint64_t)(uintptr_t)&rien;
            api->call(c, fonction(F_FUMEE), 1, (uint64_t)(uintptr_t)&mot);
            b->fumee[i].etat = FUMEE_CHERCHEE, b->fumee[i].essais = 0, b->fumee[i].fois++;
        }
        if (b->fumee[i].etat == FUMEE_CHERCHEE) {   // une requête ne la voit parfois qu'à l'étape suivante
            int n;
            if (fumee_prendre(c, vm, transf, b->fumee[!i].cle.rec, &b->fumee[i].cle, &n)) {
                b->fumee[i].etat = FUMEE_TENUE;
                if (g_trace) api->log("breakable parts: smoke on wing %d after %d steps", i, b->fumee[i].essais);
            } else if (++b->fumee[i].essais > 40) {
                b->fumee[i].etat = FUMEE_PERDUE;
                if (g_trace) api->log("breakable parts: no smoke found for wing %d, %d%s trails in the game", i, n, n >= TRAINEES_MAX ? " or more" : "");
            }
        }
        if (b->fumee[i].etat == FUMEE_TENUE && !fumee_tenir(c, vm, entite, b->fumee[i].cle, v3(10, kCote[i] * 56, 0))) {
            // éteinte sans nous, par exemple l'option ôtée un moment : une autre, mais pas sans fin
            b->fumee[i].etat = b->fumee[i].fois < 8 ? FUMEE_DEMANDEE : FUMEE_PERDUE, b->fumee[i].cle = (Cle){0};
            if (g_trace) api->log("breakable parts: the smoke of wing %d is gone", i);
        }
    }
}

// Une aile cède : le bruit, et la manette. (Aussi pour vrille.h.)
static void craquer(void) {
    sonner(SON_CASSE);
    const float force[] = {0, 0.5f, 0.8f, 1.0f}, f = force[reglage(R_SECOUSSE)];
    if (hud && f > 0) hud->rumble(0.9f * f, 0.45f * f, 190);
}
// Un tir du joueur vient de lui prendre `perte` points de vie : pour quelle partie ?
static void compter(SarCpu *c, uint64_t vm, const Valeur *lui, Blesse *b, int tir, int perte, int reste, uint64_t ns) {
    Vise s;
    LIRE(s, g_vise);
    const char *quoi = "not the ship locked by the player";
    if (s.v.actif && !s.seul && frais(ns, s.ns) && meme_ennemi(s.v.cle, b->cle)) {
        const int i = s.v.cle.partie - ZONE;
        if (zone(s.v.cle) && b->cassees >> i & 1) quoi = "a wing already broken";
        else if (zone(s.v.cle)) {
            quoi = i ? "right wing" : "left wing";
            b->coups[i] += tir >= 3 && tir <= 8 ? 3 : 1;   // un tir chargé, une bombe
            if (b->coups[i] >= coups_qu_il_faut()) {
                quoi = i ? "right wing, broken" : "left wing, broken";
                b->cassees |= 1 << i, b->quand[i] = ns, b->fumee[i].etat = FUMEE_DEMANDEE;
                craquer();
            }
        } else if (casse_montree()) {
            const int plus_ = perte * (borne((float)reglage(R_MOTEUR), 100, 400) - 100) / 100 + 0.5f, laisse_ = reste - plus_ < 1 ? 1 : reste - plus_;
            quoi = "engines";
            if (laisse_ < reste) ecrire_i(c, vm, lui, P_VIE, laisse_);
        } else quoi = "the whole ship";
    }
    if (g_trace) api->log("breakable parts: hit by shot %d, life %d -> %d (now %d): %s; wings hit %d and %d times of %d", tir, reste + perte, reste, lire_i(lire64(b->cle.rec) + 0x348),
                          quoi, b->coups[0], b->coups[1], coups_qu_il_faut());
}

// Pour les vols d'essai : comment vole chacun des quatre, aile cassée ou non. Chaque vaisseau n'est lu que par sa propre étape.
static void observer(uint64_t moi, const Blesse *b, int p_no, int avant, uint64_t ns) {
    static struct { uint64_t qui, depuis; float lacet, tourne; int roule; } vus[4];
    const int i = p_no - 4, apres = lire_i(moi + 0x5c), roule = lire_i(moi + 0x500) != 0;
    const float lacet = lire_f(moi + 0x98);
    if (vus[i].qui != b->cle.rec) {
        api->log("check wolf %d: arrives, life %d", p_no, lire_i(moi + 0x348));
        vus[i].qui = b->cle.rec, vus[i].depuis = ns, vus[i].lacet = lacet, vus[i].tourne = 0, vus[i].roule = roule;
    }
    if (fini(v3(lacet, 0, 0))) vus[i].tourne += fabsf(replier(lacet - vus[i].lacet)), vus[i].lacet = lacet;
    if (apres != avant && apres >= 7 && apres <= 10)
        api->log("check wolf %d: starts %s (state %d -> %d), wings broken %d", p_no, apres == 7 ? "a loop" : apres == 10 ? "a roll" : "a turn back", avant, apres, b->cassees);
    if (roule && !vus[i].roule && apres != 7 && apres != 10) api->log("check wolf %d: starts %s (state %d, time1 %d), wings broken %d", p_no, apres == 8 ? "a swerve in a turn back" : "a swerve", apres, lire_i(moi + 0x32c), b->cassees);
    vus[i].roule = roule;
    if (ns - vus[i].depuis < 2000000000ull) return;
    api->log("check wolf %d: life %d of %d, state %d, wings broken %d, turn speed %.2f of %.2f, turned %.1f degrees in %.1f s, smoke %d %d", p_no, lire_i(moi + 0x348), lire_i(moi + 0x510), apres, b->cassees,
             lire_f(moi + 0x490), lire_f(moi + 0x494), vus[i].tourne, (double)(ns - vus[i].depuis) * 1e-9, b->fumee[0].etat, b->fumee[1].etat);
    vus[i].depuis = ns, vus[i].tourne = 0;
}

// L'étape d'un vaisseau du script « wolf » (tick) : il décide, vire, avance, tire, puis reçoit les coups notés depuis la dernière.
static void sur_loup(SarCpu *c) {
    uint64_t vm, garde[31];
    const uint64_t moi = instance(c->x[0], &vm), ns = maintenant_ns();
    const int p_no = moi ? lire_i(moi + 0x344) : 0;
    if (!moi || !reglage(R_CASSE) || p_no < 4 || p_no > 7 || lire_i(moi + 0x3c) != 2 || !est_type(moi, TYPE_LOUP) || a_plusieurs(ns / 1000000u)) {
        api->call_original(c);
        return;
    }
    const uint64_t f = lire64(moi + 8);
    if (!bonne(f) || objet_de(f, lire_i(f + 0x40)) != moi) {
        api->call_original(c);
        return;
    }
    const int vie = lire_i(moi + 0x348), touche = lire_i(moi + 0x60), de = lire_i(moi + 0x6c), tir = lire_i(moi + 0x70), etat = lire_i(moi + 0x5c);
    Blesse b;
    const int connu = blesse_lire((Cle){f, lire_i(f + 0x40), -1}, &b);
    if (connu && vie > b.vie) b = (Blesse){.cle = b.cle};   // remis à neuf : un autre combat
    const Valeur lui = valeur_composant(b.cle);
    int cache = 0;
    if (b.cassees) {
        memcpy(garde, c->x, sizeof garde);
        cache = retenir(c, vm, moi, &lui, f, etat);
        memcpy(c->x, garde, sizeof garde);
    }
    api->call_original(c);
    if (g_trace && lire_i(moi + 0x3c) == 2) observer(moi, &b, p_no, etat, ns);
    if ((!connu && !touche) || objet_de(b.cle.rec, b.cle.gen) != moi) return;
    memcpy(garde, c->x, sizeof garde);
    if (cache && lire_i(moi + 0x5c) == ETAT_VIDE) ecrire_i(c, vm, &lui, P_ETAT, etat);
    const int reste = lire_i(moi + 0x348), vit = lire_i(moi + 0x3c) == 2 && reste > 0;
    if (g_trace && touche && (de != 1 || reste >= vie)) api->log("breakable parts: a hit that doesn't count: from %d, shot %d, life %d -> %d, state %d", de, tir, vie, reste, etat);
    if (vit && touche && de == 1 && reste < vie) compter(c, vm, &lui, &b, tir, vie - reste, reste, ns);   // de 1 : le joueur
    if (vit && b.cassees) {
        const float k = 1 - borne((float)reglage(R_VIRAGE), 0, 80) / 100.0f, vire = lire_f(moi + 0x494) * (b.cassees == 3 ? k * k : k);
        if (k < 1 && vire > 0 && lire_f(moi + 0x490) > vire) ecrire_f(c, vm, &lui, P_VIRAGE, vire);
        const uint64_t entite = entite_de(b.cle.rec);
        if (entite) fumer(c, vm, moi, entite, &b);
    }
    b.vie = lire_i(moi + 0x348), b.vu = ns;
    if (connu || b.cassees || b.coups[0] || b.coups[1]) blesse_poser(&b);
    memcpy(c->x, garde, sizeof garde);
}

// --------------------------------------------------------------------------------------------------------------- à l'écran

static void disque(Toile *t, float x, float y, float r, uint32_t col) {
    enum { N = 14 };
    float p[2 * N];
    for (int i = 0; i < N; i++) p[2 * i] = x + r * cosf(6.2831853f * (float)i / N), p[2 * i + 1] = y + r * sinf(6.2831853f * (float)i / N);
    t->convexe(t, p, N, col);
}
// Une lame de (x0, y0) à (x1, y1), large de l0 puis de l1
static void lame_entre(Toile *t, float x0, float y0, float x1, float y1, float l0, float l1, uint32_t col) {
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.5f) return;
    const float nx = -dy / l * 0.5f, ny = dx / l * 0.5f;
    const float p[8] = {x0 + nx * l0, y0 + ny * l0, x1 + nx * l1, y1 + ny * l1, x1 - nx * l1, y1 - ny * l1, x0 - nx * l0, y0 - ny * l0};
    t->convexe(t, p, 4, col);
}
static void casse_dessiner(const SarHudCanvas *c, Toile *t, const Vise *s, uint64_t ns) {
    static Marques m;
    if (!reglage(R_CASSE) || !s->v.actif || s->seul) return;
    LIRE(m, g_marques);
    if (!frais(ns, m.ns) || m.qui != empreinte_entiere(s->v.cle)) return;
    const float u = c->scale, W = c->width, H = c->height, monte = borne((float)(int64_t)(ns - m.depuis) * 1e-6f / 160, 0, 1);
    const float bat = 0.5f + 0.5f * sinf((float)(ns / 1000000u % 1000u) * 0.0062831853f);   // un battement par seconde
    float cx = 0, cy = 0, zoom = 1;   // le milieu du vaisseau, d'où ses marques s'écartent quand il est loin
    if (m.n >= 2 && (m.m[0].genre == MARQUE_AILE || m.m[0].genre == MARQUE_LAME)) {   // vrille : d'un bout d'aile à l'autre, 128 ou 92
        const Endroit g = suite_lire(&m.m[0].s[0], ns), d = suite_lire(&m.m[1].s[0], ns);
        cx = 0.5f * (g.x + d.x), cy = 0.5f * (g.y + d.y), zoom = borne(LARGEUR_MIN * u / fmaxf((m.m[0].genre == MARQUE_AILE ? 128 : 92) * g.r * H / 5, 1), 1, 6);
    }
    for (int i = 0; i < m.n; i++) {
        const Marque *x = &m.m[i];
        if (!x->vue) continue;
        const uint32_t ton = x->rouge ? 0x3A30FFu : 0x32D2FFu;
        const float fort = monte * (x->choisie ? 0.72f + 0.20f * bat : 0.42f);
        Endroit e[3];
        const int combien = x->genre == MARQUE_AILE ? 3 : x->genre == MARQUE_POINT ? 1 : 2;   // vrille : une lame en a deux aussi
        int dedans = 1;
        for (int j = 0; j < combien; j++) {
            e[j] = suite_lire(&x->s[j], ns), dedans &= e[j].dedans;
            if (zoom > 1) e[j].x = cx + (e[j].x - cx) * zoom, e[j].y = cy + (e[j].y - cy) * zoom, e[j].r *= zoom;
        }
        if (!dedans) continue;
        if (x->genre == MARQUE_AILE || x->genre == MARQUE_LAME) {   // vrille
            const float k = x->cassee ? (float)(int64_t)(ns - x->cassee) / (float)ECLAT : 0;
            if (k >= 1 || k < 0) continue;
            const float l0 = fmaxf(e[0].r * H * 2, 5 * u) * (1 + 1.5f * k), l1 = l0 * 0.38f;
            const uint32_t col = x->cassee ? couleur(melange(0xFFFFFFu, 0x2A6CFFu, borne(k * 2, 0, 1)), 1 - k) : couleur(ton, fort);
            for (int j = 1; j < combien; j++) {
                lame_entre(t, e[0].x * W, e[0].y * H, e[j].x * W, e[j].y * H, l0 + 3 * u, l1 + 3 * u, couleur(0, 0.30f * (x->cassee ? 1 - k : monte)));
                lame_entre(t, e[0].x * W, e[0].y * H, e[j].x * W, e[j].y * H, l0, l1, col);
            }
        } else {
            for (int j = 0; j < combien; j++) {
                const float r = x->genre == MARQUE_MOTEURS ? fmaxf(e[j].r * H, 4.5f * u) : borne(e[j].r * H * 0.45f, 9 * u, 46 * u);
                disque(t, e[j].x * W, e[j].y * H, r * (x->choisie ? 1.75f + 0.25f * bat : 1.7f), couleur(ton, fort * 0.38f));
                disque(t, e[j].x * W, e[j].y * H, r, couleur(ton, fort));
            }
        }
    }
}
#endif
