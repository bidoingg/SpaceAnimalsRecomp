// cockpit.h : ce que montrent les instruments de la vue intérieure, lu dans le jeu. Inclus une fois, par starfox_extras.c, après
// combat.h et tableau.h (qui les dessine). Rien n'est modifié ici : ni le vaisseau, ni les ennemis.
//
// cockpit_etape() passe après viser(), à chaque passage du réticule du joueur, sur le fil des scripts ; cockpit_dessiner() à chaque
// image, sur celui qui la présente.
#ifndef COCKPIT_H
#define COCKPIT_H

static struct { uint64_t ns; Instruments i; } g_cockpit;   // sous g_mx ; ns : la dernière étape vue de l'intérieur

static int cockpit_voulu(void) { return hud && (reglage(R_COCKPIT) || reglage(R_VISEUR)); }

// ---------------------------------------------------------------------------------------------------------------- le radar

#define FICHE_EQUIPIER 0x0a51ade9u   // la classe des trois équipiers

// Ce qu'est cet ennemi (au sens du jeu : tout ce qui descend d'enemy_base) sur le radar ; -1 : rien à y faire
static int genre_echo(uint64_t o) {
    const uint64_t type = lire64(o);
    if (lire_u(type + 0x30) == FICHE_EQUIPIER) return E_AMI;
    const int x = espece(type);
    if (x == X_RIEN || x == X_ROCHE || x == X_PORTE || x == X_LEVIER) return -1;
    if (x >= X_BOSS || x == X_MECHBETH) return E_BOSS;
    if (!(lire_o(o + 0xf4) & 1)) return -1;   // caché
    if (x == X_KATINA) return lire_i(o + 0x368) == 1 ? E_AMI : E_ENNEMI;
    if (x == X_LOUP) {
        const int p = lire_i(o + 0x344);
        return p < 4 || p == 8 || p == 9 ? E_AMI : E_ENNEMI;
    }
    if (x == X_MOTIF) {
        const int genre = lire_i(o + 0x364);
        float malus = 0;
        if (lire_o(o + 0x496) & 1 || genre == 2 || genre == 7 || genre == 43 || genre == 85 || genre == 86) return E_AMI;
        if (genre == 78) return E_OBJET;   // une caisse de ravitaillement
        if (!motif_visable(genre, lire_f(o + 0xa0), &malus) || malus >= 0.5f) return -1;
        return genre == 77 ? E_TIR : E_ENNEMI;
    }
    return x == X_PETIT && fabsf(lire_f(o + 0xa0)) < 0.001f ? -1 : E_ENNEMI;   // sans hauteur de visée : un décor
}
// Tout ce qui est autour, d'après les champs que les scripts tiennent à 30 Hz : le moteur n'est appelé que pour la liste.
// d : la direction qui est en haut du radar. Les plus proches d'abord, après la cible et les boss. Rend combien d'échos.
static int balayer(SarCpu *c, uint64_t vm, V3 ici, V3 d, float portee, const Verrou *v, Echo *sortie, int max) {
    static uint64_t fiches[REQUETE_MAX];   // un seul fil à la fois
    float rangs[ECHOS_MAX];
    struct { uint64_t vm, e, nom; uint32_t type, zero; uint64_t rien[8], sortie; int32_t place, zero2; uint64_t fin; } q = {
        .vm = vm, .e = lire64(g_main + 0xf0ac058), .nom = g_main + TYPE_ENNEMI, .type = 0x8bea816f, .sortie = (uint64_t)(uintptr_t)fiches, .place = REQUETE_MAX};
    if (!bonne(q.e)) return 0;
    const int total = (int32_t)(uint32_t)api->call(c, fonction(F_REQUETE), 1, (uint64_t)(uintptr_t)&q);
    const V3 a = unitaire(v3(d.x, d.y, 0)), droite = v3(a.y, -a.x, 0);
    int n = 0;
    for (int i = 0; i < total && i < REQUETE_MAX; i++) {
        const uint64_t f = fiches[i];
        if (!bonne(f)) continue;
        const int32_t gen = lire_i(f + 0x40);
        const uint64_t o = objet_de(f, gen);
        if (!o || lire_i(o + 0x3c) != 2) continue;   // 2 : en vie
        const V3 m = moins(v3(-lire_f(o + 0x84), -lire_f(o + 0x88), lire_f(o + 0x8c)), ici);
        const float loin = sqrtf(m.x * m.x + m.y * m.y);
        if (!fini(m) || loin > 3 * portee) continue;
        const int visee = v->actif && v->cle.rec == f && v->cle.gen == gen, genre = visee ? E_CIBLE : genre_echo(o);
        if (genre < 0 || (loin > portee && (genre == E_ENNEMI || genre == E_TIR || genre == E_OBJET))) continue;
        const float rang = genre == E_CIBLE ? -2 : genre == E_BOSS ? -1 : loin;
        int k;
        if (n < max) k = n++;
        else if (rangs[n - 1] > rang) k = n - 1;
        else continue;
        for (; k > 0 && rangs[k - 1] > rang; k--) sortie[k] = sortie[k - 1], rangs[k] = rangs[k - 1];
        sortie[k] = (Echo){scalaire(m, droite) / portee, scalaire(m, a) / portee, m.z / portee, (uint8_t)genre}, rangs[k] = rang;
    }
    return n;
}

// ----------------------------------------------------------------------------------------------------- la cible en fil de fer

static const char *nom_cible(uint64_t o) {
    static const char *const noms[] = {
        [X_PETIT] = "ENEMY", [X_MOTIF] = "ENEMY", [X_LOUP] = "ACE", [X_KATINA] = "FIGHTER", [X_MARQUE] = "ENEMY", [X_ROCHE] = "ROCK", [X_PORTE] = "LATCH",
        [X_LEVIER] = "SWITCH", [X_TOUR] = "TOWER", [X_WAGON] = "WAGON", [X_LOCOMOTIVE] = "TRAIN", [X_MECHBETH] = "MECHBETH", [X_BOSS] = "BOSS", [X_GRANGA] = "GRANGA",
        [X_PORTEUR] = "CARRIER", [X_CREUSEUR] = "CRUSHER", [X_SHOGUN] = "SHOGUN", [X_SPYBORG] = "SPYBORG", [X_SOUCOUPE] = "SAUCERER", [X_BOLSE] = "BOLSE", [X_GOLEMECH] = "GOLEMECH",
        [X_ANDROSS] = "ANDROSS", [X_CERVEAU] = "BRAIN", [X_GORGON] = "GORGON", [X_SARUMARINE] = "SARUMARINE", [X_GORAS] = "GORAS", [X_VULCAIN] = "VULCAIN", [X_BACOON] = "BACOON"};
    const int x = espece(lire64(o));
    if (x == X_MOTIF) {
        const int genre = lire_i(o + 0x364);
        if (genre == 17) return "CRUISER";
        if (genre == 13 || genre == 61 || genre == 62 || genre == 65 || genre == 95 || genre == 97) return "ROCK";
        if (genre == 77) return "MISSILE";
    }
    return x > X_RIEN && x < (int)(sizeof noms / sizeof *noms) && noms[x] ? noms[x] : "ENEMY";
}
// Ses boîtes de collision, là où elles sont et comme elles sont tournées, vues du vaisseau (l'axe du réticule est devant).
static int relever_fils(SarCpu *c, uint64_t vm, const Verrou *v, V3 axe, Fil *sortie) {
    const uint64_t o = objet_de(v->cle.rec, v->cle.gen), ent = o ? entite_de(v->cle.rec) : 0;
    uint64_t f[40];
    Bloc b[FILS_MAX];
    float gros[FILS_MAX];
    int n = 0, nf = 0;
    if (!ent) return 0;
    if (espece(lire64(o)) >= X_BOSS) {   // le moteur range celles d'un boss dans une liste
        const Liste l = liste(o, 0x3a0);
        for (int i = 0; i < l.n && nf < 40; i++) {
            const uint64_t e = l.valeurs + 24u * (uint32_t)i, x = lire_o(e + 0x10) == 0x12 ? objet_de(lire64(e), lire_i(e + 8)) : 0;
            if (x && lire_o(x + 0x64)) f[nf++] = x;
        }
    }
    if (!nf) nf = formes(ent, -1, f, 40);
    for (int i = 0; i < nf; i++) {   // les plus grosses ; celle qui est visée, toujours
        Bloc x;
        if (!bloc_de(c, vm, f[i], &x) || norme(moins(x.p, v->p)) > 4000) continue;
        if (x.rond) x.demi = fois(x.demi, 0.7f);
        const int visee = v->cle.partie >= 0 && norme(moins(x.p, v->p)) < 5;
        const float g = visee ? 1e9f : x.demi.x + x.demi.y + x.demi.z;
        if (!(g < 4500) && !visee) continue;   // une zone, pas un corps
        int k;
        if (n < FILS_MAX) k = n++;
        else if (gros[n - 1] < g) k = n - 1;
        else continue;
        for (; k > 0 && gros[k - 1] < g; k--) b[k] = b[k - 1], gros[k] = gros[k - 1];
        b[k] = x, gros[k] = g;
    }
    const V3 z = unitaire(axe), x = unitaire(vectoriel(z, v3(0, 0, 1))), y = vectoriel(x, z);
    V3 bas = v3(1e9f, 1e9f, 1e9f), haut = fois(bas, -1);
    for (int i = 0; i < n; i++) {
        sortie[i].visee = gros[i] > 1e8f;
        for (int k = 0; k < 8; k++) {
            const V3 d = b[i].demi, l = q_tourner(b[i].q, v3(k & 1 ? d.x : -d.x, k & 2 ? d.y : -d.y, k & 4 ? d.z : -d.z)), p = moins(plus(b[i].p, l), v->p);
            const V3 s = v3(scalaire(p, x), scalaire(p, y), scalaire(p, z));
            sortie[i].coin[k] = s;
            bas = v3(fminf(bas.x, s.x), fminf(bas.y, s.y), fminf(bas.z, s.z)), haut = v3(fmaxf(haut.x, s.x), fmaxf(haut.y, s.y), fmaxf(haut.z, s.z));
        }
    }
    if (!n || !fini(bas) || !fini(haut)) return 0;
    // au milieu, et à la taille du cadre : elle ne change que doucement, ses parties bougent
    static uint32_t qui;
    static float taille;
    const V3 milieu = fois(plus(bas, haut), 0.5f), d = moins(haut, bas);
    const float t = fmaxf(norme(d) / 2, 1);
    const uint32_t lui = (uint32_t)(v->cle.rec >> 3) ^ (uint32_t)v->cle.gen;
    if (lui != qui || !(taille > 0)) qui = lui, taille = t;
    else taille += 0.08f * (t - taille);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 8; k++) sortie[i].coin[k] = fois(moins(sortie[i].coin[k], milieu), 1 / taille);
    return n;
}

// ------------------------------------------------------------------------------------------------------------------ à l'étape

// Le joueur voit-il par la verrière ?
static int vue_interieure(uint64_t etat) { return lire_i(etat + 0x7c) == 1; }

// etat : l'état du vaisseau du joueur, qui vole. ns : maintenant.
static void cockpit_etape(SarCpu *c, uint64_t vm, uint64_t fiche, uint64_t ns) {
    static Instruments i;
    static uint64_t dernier, chocs;
    static float bouclier, dist;
    static uint32_t etape, cible, depuis;
    if (!cockpit_voulu()) return;
    const uint64_t etat = objet_de(fiche, lire_i(fiche + 0x40));
    if (!etat || !vue_interieure(etat)) return;
    Vise s;
    Vaisseau w;
    LIRE(s, g_vise);
    LIRE(w, g_vaisseau);
    if (!frais(ns, w.ns)) return;
    const int neuf = !frais(ns, dernier);
    if (neuf) i = (Instruments){0}, chocs = 0, cible = 0, bouclier = 0;
    dernier = ns, etape++;

    const float max = lire_f(etat + 0xa8), b = max > 0 ? borne(lire_f(etat + 0xac) / max, 0, 1) : 0;
    if (!neuf && b < bouclier - 0.001f) chocs = ns;
    bouclier = b;
    i.genre = w.genre, i.libre = w.libre, i.bouclier = b;
    i.touche = chocs ? borne(1 - (float)(ns - chocs) * 1e-9f / 0.5f, 0, 1) : 0;
    i.bombes = lire_i(etat + 0x5c), i.laser = (int)borne((float)lire_i(etat + 0x64), 0, 2), i.anneaux = lire_i(etat + 0x68), i.abattus = lire_i(etat + 0x6c);
    i.charge = borne(lire_f(etat + 0xc4), 0, 1);
    i.pousse = lire_o(etat + 0xd0) & 1, i.freine = lire_o(etat + 0xd1) & 1;
    i.t = (float)(ns % 3600000000000ull) * 1e-9f;

    // la cible
    const Verrou *v = &s.v;
    const int vise = v->actif && s.pilote && frais(ns, s.ns);
    const uint64_t o = vise ? objet_de(v->cle.rec, v->cle.gen) : 0;
    i.cherche = s.cherche && !s.seul, i.seul = s.seul;
    if (vise) {
        const uint32_t lui = empreinte(v->cle);
        if (!i.verrou || lui != cible) cible = lui, depuis = etape, dist = v->dist, i.approche = 0;
        i.approche += 0.1f * ((dist - v->dist) / ETAPE - i.approche), dist = v->dist;
        i.age = (float)(etape - depuis) * ETAPE;
        i.atteint = s.atteint, i.ferme = v->ferme, i.bombe = v->bombe, i.cachee = v->cachee != 0, i.partie = v->cle.partie == TOUT_LE_BOSS ? -1 : v->cle.partie;
        i.dist = v->dist, i.a_portee = v->dist / fmaxf(portee_laser(&w), 1), i.vie = v->vie_max > 0 && v->vie >= 0 ? borne((float)v->vie / (float)v->vie_max, 0, 1) : -1;
        if (o) snprintf(i.quoi, sizeof i.quoi, "%s", nom_cible(o));
    } else i.nfils = 0, i.vie = -1, i.partie = -1;
    if (vise && reglage(R_VISEUR) && (!i.verrou || etape % 2 == 0)) i.nfils = o ? relever_fils(c, vm, v, s.axe, i.fil) : 0;
    i.verrou = vise;

    // le radar : dix fois par seconde
    if (reglage(R_COCKPIT) && (neuf || etape % 6 == 0)) {
        i.portee = w.libre || w.genre == LANDMASTER ? 12000 : 9000;
        const Verrou personne = {0};
        i.nechos = balayer(c, vm, w.pos, norme(s.axe) > 0.5f ? s.axe : w.rail, i.portee, vise ? v : &personne, i.echo, ECHOS_MAX);
    }
    prendre();
    g_cockpit.ns = ns, g_cockpit.i = i;
    rendre();
    hud->show(400);
}

// ------------------------------------------------------------------------------------------------------------------ à l'écran

static void cockpit_dessiner(const SarHudCanvas *c, const Montre *m, uint64_t ns) {
    static Instruments i;   // un seul fil
    prendre();
    const uint64_t quand = g_cockpit.ns;
    if (frais(ns, quand)) i = g_cockpit.i;
    rendre();
    if (!frais(ns, quand)) return;
    i.ralenti = !reglage(R_RALENTI) || !g_ralenti_sur ? 0 : m->actif ? 2 : 1, i.reserve = m->sans_fin ? 1 : m->reserve;
    tableau_dessiner(c, &i, reglage(R_COCKPIT), reglage(R_VISEUR));
}
#endif
