// cockpit.h : la vue intérieure. Ce que montrent les instruments, lu dans le jeu ; où les dessiner, car le cockpit bouge un peu dans
// l'image ; et le modèle du cockpit : ses écrans éteints, le tableau de bord remonté, l'intérieur des cinématiques. Inclus une
// fois, par starfox_extras.c, après combat.h et tableau.h (qui dessine).
//
// Quatre moments, chacun sur le fil qui l'appelle :
//   - cockpit_etape(), après viser(), à chaque passage du réticule du joueur : les valeurs, le radar, les panneaux du jeu ;
//   - cockpit_place(), juste après que l'Arwing a volé, puis sur_camera(), quand sa caméra est prête : la place du cockpit ;
//   - sur_modeles(), sur_lampes(), sur_corps() : les modèles et leurs matières ;
//   - cockpit_dessiner(), à chaque image, sur le fil qui la présente.
//
// Seul l'Arwing : les autres véhicules n'ont pas de cockpit modelé. Ni le vol ni les ennemis ne sont touchés ici.
#ifndef COCKPIT_H
#define COCKPIT_H

#define TYPE_ARWING 0x0fe8a37du    // arwing_state : au-delà de +0x1cb, chaque véhicule a ses propres champs

static struct { uint64_t ns; Instruments i; } g_cockpit;   // sous g_mx ; ns : la dernière étape vue de l'intérieur
static struct { V3 pivot; int corps; } g_modele = {{1, 0, 0}, 0};   // sous g_mx : comment est posé le cockpit
static struct { uint64_t camera; Q4 q; } g_navire = {0, {0, 0, 0, 1}};   // sous g_mx : la fiche de la caméra dont on attend la place exacte ; la rotation du vaisseau
static atomic_int g_vifs;                                  // les écrans montrent les vraies valeurs : ceux du modèle s'éteignent
static atomic_int g_camera_tourne = 1;                     // l'option du jeu : la caméra penche avec le vaisseau
static int g_modeles_surs, g_panneaux_surs;                // les fonctions du jeu qu'il y faut sont bien là
static _Atomic int g_niveau = 4;                           // le niveau de détail de l'intérieur détaillé : celui des cinématiques (force_lod_cinematic, 0x93f1ac0)
static _Atomic int g_sans;                                 // (essais) RECOMP_EXTRAS_COCKPIT : ce que l'on laisse de côté
enum { SANS_PANNEAUX = 1, SANS_NOIR = 2, SANS_CAMERA = 4 };

static _Atomic uint64_t g_noir, g_fiche_corps;   // l'empreinte du cockpit dont les écrans s'éteignent ; celle du vaisseau vu de l'intérieur
static _Atomic uint64_t g_lentille;               // celle de la caméra qui est à l'œil du pilote
static uint64_t jeton(uint64_t fiche) { return bonne(fiche) ? fiche >> 3 << 24 ^ ((uint32_t)lire_i(fiche + 0x40) & 0xffffff) : 0; }   // une fiche resservie n'est plus la même

static float reel(const Valeur *v) {   // un réel des scripts
    float x;
    memcpy(&x, v->o, sizeof x);
    return x;
}
static int cockpit_voulu(void) { return hud && (reglage(R_COCKPIT) || reglage(R_VISEUR)); }
static int cockpit_suivi(void) { return cockpit_voulu() || (hud && reglage(R_INTERIEUR)); }   // il faut savoir où il est

// ------------------------------------------------------------------------------------------------------ le jeu, par ailleurs

// Les fiches de tous les composants d'un type (son nom haché ; nom : où il est écrit dans main) ; appele : celui des composants, 0 tous
static int requete(SarCpu *c, uint64_t vm, uint32_t type, uint32_t nom, uint32_t appele, uint64_t *fiches, int max) {
    struct { uint64_t vm, e, nom; uint32_t type, zero; uint64_t rien[8], sortie; int32_t place, zero2; uint64_t fin; } q = {
        .vm = vm, .e = lire64(g_main + 0xf0ac058), .nom = g_main + nom, .type = type, .rien = {appele ? g_main + appele : 0}, .sortie = (uint64_t)(uintptr_t)fiches, .place = max};
    if (!bonne(q.e)) return 0;
    const int n = (int32_t)(uint32_t)api->call(c, fonction(F_REQUETE), 1, (uint64_t)(uintptr_t)&q);
    return n < 0 ? 0 : n < max ? n : max;
}

// Les panneaux du jeu que le tableau de bord remplace : le bouclier et la propulsion (0), les ailes (6), la carte (8). Le jeu
// (hud_set_individual_elements, 0xac66fc0) envoie « show_panel » à celui qui porte ce nom ; nous aussi : cette fonction-là ne
// peut être appelée que par un autre script, avec la table de ses liens.
static const uint32_t kPanneaux[9] = {[0] = 0xc082ce8, [6] = 0xc0eab02, [8] = 0xc0b066e};
enum { MONTRER = 0xc0a444d };
static int panneaux_connus(void) {   // ces noms sont bien écrits là
    return !memcmp(sar_guest_ptr(g_main + kPanneaux[0]), "HUD_Top_Left_Panel", 19) && !memcmp(sar_guest_ptr(g_main + kPanneaux[6]), "HUD_Bottom_Left_Panel", 22) &&
           !memcmp(sar_guest_ptr(g_main + kPanneaux[8]), "HUD_Bottom_Right_Panel", 23) && !memcmp(sar_guest_ptr(g_main + MONTRER), "show_panel", 11);
}
static void panneau(SarCpu *c, uint64_t vm, int quel, int visible) {
    uint64_t f[8];
    const int n = requete(c, vm, 0x1efc502d, 0xc0680bc, kPanneaux[quel], f, 8);
    for (int i = 0; i < n; i++) {
        if (!bonne(f[i])) continue;
        const Valeur oui = valeur(3, &visible, 1);
        const struct { uint64_t valeurs; int32_t n, place; uint64_t rien; } liste_ = {(uint64_t)(uintptr_t)&oui, 1, -16, 0};   // -16 : elle est sur une pile
        const uint64_t ou = (uint64_t)(uintptr_t)&liste_, mot = g_main + MONTRER, lui[2] = {f[i], (uint32_t)lire_i(f[i] + 0x40)};
        const int attendre = 0;
        const Valeur a[4] = {valeur(0xf, &mot, 8), valeur(0x12, lui, sizeof lui), valeur(0x15, &ou, 8), valeur(3, &attendre, 1)};
        Valeur r;
        moteur(c, F_EVENEMENT, vm, a, &r);
    }
}
// caches : un bit par panneau ; redire : au bout de combien de temps (ns), car d'autres scripts du jeu écrivent là aussi ; 0 : jamais
static void panneaux(SarCpu *c, uint64_t vm, int caches, uint64_t redire, uint64_t ns) {
    static int avant;
    static uint64_t quand;
    static const int8_t nos[] = {0, 6, 8};
    if (!g_panneaux_surs) return;
    const int encore = redire && caches && ns - quand > redire;
    if (caches == avant && !encore) return;
    for (int i = 0; i < 3; i++) {
        const int bit = 1 << nos[i];
        if (caches & bit) panneau(c, vm, nos[i], 0);
        else if (avant & bit) panneau(c, vm, nos[i], 1);
    }
    if (g_trace && caches != avant) api->log("cockpit: the game's panels to hide: %x (was %x)", caches, avant);
    avant = caches, quand = ns;
}
// (essais) Une demi-seconde après, ce qu'en ont fait les panneaux : pour chacun, « caché de force » (+0x55) et « voulu » (+0x53)
static void verifier_panneaux(SarCpu *c, uint64_t vm, int caches, uint64_t ns) {
    static int avant = -1;
    static uint64_t quand;
    if (caches != avant) avant = caches, quand = ns;
    if (!quand || ns - quand < 600000000u) return;
    uint64_t f[16];
    char dit[80];
    const int n = requete(c, vm, 0x1efc502d, 0xc0680bc, 0, f, 16);
    int l = 0;
    dit[0] = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t o = bonne(f[i]) ? objet_de(f[i], lire_i(f[i] + 0x40)) : 0;
        l += snprintf(dit + l, sizeof dit - (size_t)l, " %d%d", o ? lire_o(o + 0x55) : 9, o ? lire_o(o + 0x53) : 9);
    }
    api->log("cockpit: asked %x, %d panels (forced off, wanted):%s", caches, n, dit);
    quand = 0;
}

// Les messages de l'équipe s'affichent là où est l'écran du milieu. Leur fenêtre n'existe que le temps d'un message ; 1 : elle est montrée.
static int radio(SarCpu *c, uint64_t vm, uint64_t ns) {
    static struct { uint64_t f; int32_t gen; } vus[4];
    static uint64_t cherche;
    static int n;
    for (;;) {
        int bons = 0, dit = 0;
        for (int i = 0; i < n; i++) {
            const uint64_t o = objet_de(vus[i].f, vus[i].gen);
            if (est_type(o, 0xfcf971bau)) bons++, dit |= lire_o(o + 0x173) & 1;
        }
        if ((bons && bons == n) || ns - cherche <= 200000000u) return dit;
        uint64_t f[4];
        const int m = requete(c, vm, 0xfcf971bau, 0xc1d8be1, 0, f, 4);
        cherche = ns, n = 0;
        for (int i = 0; i < m; i++)
            if (bonne(f[i])) vus[n].f = f[i], vus[n].gen = lire_i(f[i] + 0x40), n++;
        static int dites;
        if (g_trace && n && dites < 20) dites++, api->log("cockpit: %d message windows found", n);
    }
}

// ---------------------------------------------------------------------------------------------------------------- le radar

enum { C_AUTRE, C_AMI, C_BONUS, C_CAISSE, C_RIEN };
static int classe(uint64_t type) {   // d'après son nom et ceux de ses ancêtres
    static const struct { uint32_t nom; uint8_t c; } kClasses[] = {   // le premier trouvé l'emporte
        {0x0a51ade9, C_AMI},                                                                                      // les équipiers
        {0xeb171fd3, C_RIEN}, {0x6e8f5101, C_RIEN}, {0x3a274b0e, C_RIEN}, {0x3d8c012a, C_RIEN}, {0x4f0f82b7, C_BONUS},   // portes, embranchements ; le reste des bonus
        {0x8339cfde, C_CAISSE}, {0xb1c6c5ae, C_CAISSE},
        {0xc5af6b08, C_RIEN}, {0x2dc6f842, C_RIEN}, {0xd019fc82, C_RIEN}, {0xa51b2ed9, C_RIEN}, {0xc056ecac, C_RIEN},    // effets, lignes, déclencheurs
        {0xfb5624b6, C_RIEN}, {0x135a0629, C_RIEN}, {0x25770453, C_RIEN}, {0x5ead1b7b, C_RIEN},
    };
    enum { N = sizeof kClasses / sizeof *kClasses };
    static struct { uint64_t type; uint32_t nom; uint8_t c; } vues[256];   // un seul fil à la fois
    const uint32_t nom = lire_u(type + 0x30), k = (uint32_t)(type >> 4) * 2654435761u >> 24;
    if (vues[k].type == type && vues[k].nom == nom) return vues[k].c;
    const uint64_t l = lire64(type + 0x128);
    const int n = lire_i(type + 0x130);
    int rang = N;
    for (int j = 0; j < rang; j++)
        if (kClasses[j].nom == nom) rang = j;
    for (int i = 0; l && !(l & 3) && i < n && i < 32; i++)
        for (int j = 0; j < rang; j++)
            if (kClasses[j].nom == lire_u(l + 4u * (uint32_t)i)) rang = j;
    vues[k].type = type, vues[k].nom = nom, vues[k].c = rang < N ? kClasses[rang].c : C_AUTRE;
    return vues[k].c;
}
// Ce qu'est cet ennemi (au sens du jeu : tout ce qui descend d'enemy_base) sur le radar ; -1 : rien à y faire
static int genre_echo(uint64_t o) {
    const uint64_t type = lire64(o);
    switch (classe(type)) {
    case C_AMI: return lire_i(o + 0x40) == 199 ? -1 : E_AMI;      // 199 : le jeu cache aussi son nom
    case C_BONUS: return lire_i(o + 0x5c) == 0 ? E_OBJET : -1;    // pas encore ramassé
    case C_CAISSE: return E_OBJET;
    case C_RIEN: return -1;
    }
    const int x = espece(type);
    if (x == X_RIEN || x == X_ROCHE || x == X_PORTE || x == X_LEVIER) return -1;
    if (x >= X_BOSS || x == X_MECHBETH) return E_BOSS;
    if (!(lire_o(o + 0xf4) & 1)) return -1;   // caché
    if (x == X_KATINA) return lire_i(o + 0x368) == 1 ? E_AMI : E_ENNEMI;
    if (x == X_LOUP) {
        const int p = lire_i(o + 0x344);
        if (lire_u(type + 0x30) == 0xc88328b9 && lire_o(o + 0x51d) & 1) return -1;   // Star Wolf, hors scène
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
// a, droite : ce qui est en haut et à droite du radar. Les plus proches d'abord, après la cible et les boss. Rend combien d'échos.
static int balayer(SarCpu *c, uint64_t vm, V3 ici, V3 a, V3 droite, float portee, const Verrou *v, Echo *sortie, int max) {
    static uint64_t fiches[REQUETE_MAX];   // un seul fil à la fois
    float rangs[ECHOS_MAX];
    const int total = requete(c, vm, 0x8bea816f, TYPE_ENNEMI, 0, fiches, REQUETE_MAX);
    int n = 0;
    for (int i = 0; i < total; i++) {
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
// Les équipiers : leur bouclier, et s'ils volent ici
static void equipe(SarCpu *c, uint64_t vm, uint64_t vaisseau, Instruments *i) {
    const uint64_t aide = objet_lie(c, vm, vaisseau, 0x58, NULL), eux = aide ? objet_lie(c, vm, aide, 0x120, NULL) : 0;
    for (uint32_t k = 0; k < 3; k++) {   // Falco, Slippy, Peppy
        const int vie = eux ? lire_i(eux + 0x38 + 4 * k) : 0;
        const uint64_t o = vie > 0 ? objet_lie(c, vm, eux, 0x98 + 0x18 * k, NULL) : 0;
        i->equipier[k].la = eux && vie <= 0 ? -1 : o && lire_i(o + 0x3c) == 2 && lire_i(o + 0x40) != 199;
        i->equipier[k].vie = borne((float)vie / 255, 0, 1);
    }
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
// Ses boîtes de collision, là où elles sont et comme elles sont tournées, vues du vaisseau : l'axe du réticule est devant, et le
// haut est celui du cockpit (navire : sa rotation), où ce dessin est posé.
static int relever_fils(SarCpu *c, uint64_t vm, const Verrou *v, V3 axe, Q4 navire, Fil *sortie) {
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
    if (zone(v->cle) && n && n < FILS_MAX) b[n] = (Bloc){.p = v->p, .demi = v3(12, 12, 12), .q = b[0].q}, gros[n++] = 1e9f;   // casse : une aile n'a pas de boîte
    const V3 z = unitaire(axe), haut0 = q_tourner(navire, v3(0, 0, 1)), x = unitaire(vectoriel(z, fabsf(scalaire(haut0, z)) < 0.98f ? haut0 : v3(0, 0, 1))), y = vectoriel(x, z);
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
    // au milieu, et à la taille du cadre : elle ne diminue que doucement, ses parties bougent
    static uint32_t qui;
    static float taille;
    const V3 milieu = fois(plus(bas, haut), 0.5f), d = moins(haut, bas);
    const float t = fmaxf(norme(d) / 2, 1);
    const uint32_t lui = (uint32_t)(v->cle.rec >> 3) ^ (uint32_t)v->cle.gen;
    if (lui != qui || !(taille > t)) qui = lui, taille = t;
    else taille += 0.08f * (t - taille);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 8; k++) sortie[i].coin[k] = fois(moins(sortie[i].coin[k], milieu), 1 / taille);
    return n;
}

// ------------------------------------------------------------------------------------------------------------------ à l'étape

// Le joueur, dont le vaisseau vole, voit-il par la verrière ? La règle du jeu (main+0x9288be0). cam : l'objet de sa caméra.
static int vue_interieure(uint64_t etat, uint64_t cam) {
    if (!est_type(etat, TYPE_ARWING) || lire_i(etat + 0x7c) != 1 || lire_i(etat + 0x38) != 3 || lire_o(etat + 0xdf) & 1) return 0;
    if (est_type(cam, TYPE_CAMERA) && lire_o(cam + 0xec) & 1) return 0;   // une caméra que le niveau dirige
    return !((lire_o(etat + 0x209) | lire_o(etat + 0x20a)) & 1) || atomic_load(&g_camera_tourne);   // un demi-tour, un looping
}

// moi : le réticule du joueur. fiche : celle de l'état de son vaisseau, s'il vole. ns : maintenant.
static void cockpit_etape(SarCpu *c, uint64_t vm, uint64_t moi, int pilote, uint64_t fiche, uint64_t ns) {
    static Instruments i;
    static uint64_t dernier, chocs, message;
    static float points, dist, aile_max;
    static uint32_t etape, cible, depuis;
    static int caches;
    if (!pilote && atomic_load(&g_vifs)) {
        Valeur pas;
        moteur(c, F_TEMPS, vm, NULL, &pas);
        if (!(reel(&pas) > 0)) return;   // une pause : tout reste
    }
    const int veut = pilote && cockpit_voulu() && bonne(fiche) && !a_plusieurs(ns / 1000000u);
    const uint64_t etat = veut ? objet_de(fiche, lire_i(fiche + 0x40)) : 0;
    const uint64_t vaisseau = etat ? objet_lie(c, vm, moi, 0x50, NULL) : 0, cam = vaisseau ? objet_lie(c, vm, vaisseau, 0x130, NULL) : 0;
    const uint64_t options = vaisseau ? objet_lie(c, vm, moi, 0x80, NULL) : 0;
    if (options) atomic_store(&g_camera_tourne, lire_o(options + 0x5b) & 1);
    const int dedans = vaisseau && vue_interieure(etat, cam) && !(lire_o(vaisseau + 0x218) & 1);   // +0x218 : le jeu cache ses jauges
    const int ecrans = dedans && reglage(R_COCKPIT);
    atomic_store(&g_vifs, ecrans);
    // Les panneaux du jeu reviennent dès que l'on voit du dehors ; sauf quand il cache lui-même ses jauges, par la même fonction :
    // une caméra forcée vers un boss, une cinématique, ou ce qui les cache toutes. Il les remontre ensuite, ou nous.
    if (ecrans) caches = 1 << 6 | 1 << 8 | (reglage(R_EPURE) ? 1 << 0 : 0);
    else if (caches && !film_tient(ns)) {   // (un film les a cachées toutes, et va rendre cette vue)
        const uint64_t lui = bonne(fiche) ? objet_de(fiche, lire_i(fiche + 0x40)) : 0, v = lui ? objet_lie(c, vm, moi, 0x50, NULL) : 0;
        const int option = cockpit_voulu() && reglage(R_COCKPIT) && !a_plusieurs(ns / 1000000u);
        if (!option || (lui && !(lire_o(lui + 0xdf) & 1 || lire_i(lui + 0x38) == 7 || (v && lire_o(v + 0x218) & 1)))) caches = 0;
    }
    if (g_sans & SANS_PANNEAUX) caches = 0;
    // Une caméra dirigée les remontre tous en finissant : au retour, le redire aussitôt.
    static uint64_t retour;
    static int ecrans_avant;
    if (ecrans && !ecrans_avant) retour = ns;
    ecrans_avant = ecrans;
    panneaux(c, vm, caches, !ecrans ? 0 : ns - retour < 1000000000u ? 50000000u : 500000000u, ns);
    if (g_trace && g_panneaux_surs) verifier_panneaux(c, vm, caches, ns);
    if (g_trace) {
        static int vus = -1;
        const int k = !etat ? 0 : 1 | dedans << 1 | (lire_i(etat + 0x7c) & 3) << 2 | (lire_i(etat + 0x38) & 15) << 4 | (lire_o(etat + 0xdf) & 1) << 8 |
                      (vaisseau ? (lire_o(vaisseau + 0x218) & 1) << 9 : 0) | (est_type(cam, TYPE_CAMERA) ? 1 << 10 | (lire_o(cam + 0xec) & 1) << 11 : 0) |
                      (est_type(etat, TYPE_ARWING) ? 1 << 12 | ((lire_o(etat + 0x209) | lire_o(etat + 0x20a)) & 1) << 13 | (lire_i(etat + 0x1cc) & 3) << 14 : 0);
        if (k != vus)
            api->log("cockpit: inside %d (view %d, movement %d, forced camera %d, gauges hidden %d, camera %d directed %d, Arwing %d in a figure %d area %d, camera turns %d, options %d)", dedans, k >> 2 & 3, k >> 4 & 15,
                     k >> 8 & 1, k >> 9 & 1, k >> 10 & 1, k >> 11 & 1, k >> 12 & 1, k >> 13 & 1, k >> 14 & 3, atomic_load(&g_camera_tourne), options != 0);
        vus = k;
    }
    // La propulsion : le jeu compte ce qui est dépensé, et la refuse ensuite jusqu'à ce que tout soit revenu. Vidée, c'est une
    // surchauffe ; suivie du dehors aussi, car sa réserve ne le dit plus dès qu'elle se remplit.
    static struct { uint64_t fiche; int32_t gen; int oui; } chaud;
    float energie = 1;
    int froid = 0;
    if (est_type(etat, TYPE_ARWING)) {
        const float reserve = lire_f(etat + 0x98);
        const int32_t gen = lire_i(fiche + 0x40);
        energie = reserve > 0 ? 1 - borne(lire_f(etat + 0xa0) / reserve, 0, 1) : 1, froid = lire_o(etat + 0xd3) & 1;
        chaud.oui = froid && ((chaud.oui && chaud.fiche == fiche && chaud.gen == gen) || energie < 0.02f), chaud.fiche = fiche, chaud.gen = gen;
    }
    if (!dedans) return;
    Vise s;
    Vaisseau w;
    LIRE(s, g_vise);
    LIRE(w, g_vaisseau);
    if (!frais(ns, w.ns)) return;
    const int neuf = !frais(ns, dernier);
    if (neuf) i = (Instruments){0}, chocs = 0, cible = 0, points = 0, aile_max = 0;
    dernier = ns, etape++;

    const float max = lire_f(etat + 0xa8), plein = lire_f(etat + 0xb0) > 0 ? lire_f(etat + 0xb0) : max, reste = lire_f(etat + 0xac);
    i.genre = w.genre, i.libre = w.libre;
    i.points = isfinite(reste) ? borne(reste, 0, 999) : 0, i.bouclier = plein > 0 ? borne(i.points / plein, 0, 1) : 0;
    i.renfort = !(lire_o(etat + 0xd4) & 1) && max > 256;
    if (!neuf && i.points < points - 0.5f) chocs = ns;
    points = i.points;
    i.touche = chocs ? borne(1 - (float)(ns - chocs) * 1e-9f / 0.5f, 0, 1) : 0;
    i.bombes = lire_i(etat + 0x5c), i.bombes = i.bombes < 0 ? 0 : i.bombes > 99 ? 99 : i.bombes;
    i.laser = (int)borne((float)lire_i(etat + 0x64), 0, 2), i.anneaux = (int)((uint32_t)lire_i(etat + 0x68) % 3);
    i.abattus = lire_i(etat + 0x6c), i.abattus = i.abattus < 0 ? 0 : i.abattus > 999 ? 999 : i.abattus;
    i.charge = borne(lire_f(etat + 0xc4), 0, 1);
    i.energie = energie, i.froid = froid, i.surchauffe = chaud.oui;
    i.pousse = lire_o(etat + 0xd0) & 1, i.freine = lire_o(etat + 0xd1) & 1;
    // les ailes : 60, ou 10 en expert ; à défaut, la plus grande valeur vue le dit
    const uint64_t mission = objet_lie(c, vm, vaisseau, 0x160, NULL);
    if (mission) aile_max = lire_o(mission + 0xef) & 1 ? 10 : 60;
    const float ailes[2] = {lire_f(etat + 0x1f4), lire_f(etat + 0x1f0)};   // gauche, droite
    for (int k = 0; k < 2; k++) aile_max = fmaxf(aile_max, isfinite(ailes[k]) ? ailes[k] : 0);
    for (int k = 0; k < 2; k++) i.aile[k] = !(ailes[k] > 0) ? 2 : ailes[k] < aile_max - 0.5f ? 1 : 0;
    i.t = (float)(ns % 3600000000000ull) * 1e-9f;

    // la cible
    const Verrou *v = &s.v;
    const int vise = v->actif && s.pilote && frais(ns, s.ns);
    const uint64_t o = vise ? objet_de(v->cle.rec, v->cle.gen) : 0;
    i.cherche = s.cherche && !s.seul, i.seul = s.seul, i.permis = s.permis;
    if (vise) {
        const uint32_t lui = empreinte(v->cle);
        if (!i.verrou || lui != cible) cible = lui, depuis = etape, dist = v->dist, i.approche = 0;
        i.approche += 0.1f * ((dist - v->dist) / ETAPE - i.approche), dist = v->dist;
        i.age = (float)(etape - depuis) * ETAPE;
        i.atteint = s.atteint, i.ferme = v->ferme, i.bombe = v->bombe, i.cachee = v->cachee != 0, i.partie = v->cle.partie == TOUT_LE_BOSS ? -1 : v->cle.partie;
        i.dist = v->dist, i.a_portee = fmaxf(v->dist - v->rayon, 0) / fmaxf(portee_laser(&w), 1), i.vie = s.vie;
        if (o) snprintf(i.quoi, sizeof i.quoi, "%s", nom_cible(o));
    } else i.nfils = 0, i.vie = -1, i.partie = -1;
    if (vise && reglage(R_VISEUR) && (!i.verrou || etape % 2 == 0)) {
        prendre();
        const Q4 q = g_navire.q;
        rendre();
        i.nfils = o ? relever_fils(c, vm, v, s.axe, q, i.fil) : 0;
    }
    i.verrou = vise;

    // dix fois par seconde : le radar, les équipiers, les messages
    if (reglage(R_COCKPIT) && (neuf || etape % 6 == 0)) {
        i.portee = 9000;   // celle de la carte du jeu
        const Verrou personne = {0};
        const V3 d = norme(s.axe) > 0.5f ? s.axe : w.rail, a = unitaire(v3(d.x, d.y, 0)), droite = v3(a.y, -a.x, 0);
        i.nechos = balayer(c, vm, w.pos, a, droite, i.portee, vise ? v : &personne, i.echo, ECHOS_MAX);
        equipe(c, vm, vaisseau, &i);
        const V3 centre = lire_v(etat + 0x214), demi = lire_v(etat + 0x220);
        i.bord = w.libre && fini(centre) && demi.x > 100 && demi.y > 100 && demi.x < 1e6f && demi.y < 1e6f;
        for (int k = 0; i.bord && k < 4; k++) {
            const V3 m = moins(plus(centre, v3(k == 0 || k == 3 ? demi.x : -demi.x, k < 2 ? demi.y : -demi.y, 0)), w.pos);
            i.coin[k][0] = scalaire(m, droite) / i.portee, i.coin[k][1] = scalaire(m, a) / i.portee;
        }
        if (radio(c, vm, ns)) message = ns;
        i.radio = message && ns - message < 400000000u;   // la fenêtre se referme encore un peu après
    }
    prendre();
    g_cockpit.ns = ns, g_cockpit.i = i;
    rendre();
    hud->show(400);
}

// ------------------------------------------------------------------------------------------------------- la place du cockpit

// Le cockpit et la caméra tournent avec le vaisseau, elle un peu après lui, et les secousses la penchent : une ou deux dizaines de
// pixels, davantage si l'option du jeu qui la fait pencher est coupée. Il suffit de la rotation de l'un vers l'autre.
typedef struct { uint64_t ns; Q4 q; float champ; int dedans; V3 o; } Pose_vue;   // o : de combien une secousse déplace l'œil
enum { POSES = 6, ICI = POSES - 1 };   // assez pour le plus grand retard de l'image (60 ms)
static Pose_vue g_poses[POSES];   // sous g_mx : les dernières étapes, la plus récente à la fin (ICI)
static struct { uint64_t ns; V3 e; } g_tonneau;       // sous g_mx : de combien l'intérieur détaillé s'écarte de l'œil, en tonneau
static _Atomic uint64_t g_cam_joueur;                // la fiche de l'objet qui la mène

static Q4 q_inverse(Q4 q) { return (Q4){-q.x, -q.y, -q.z, q.w}; }
static float q_scalaire(Q4 a, Q4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
static int rotation(SarCpu *c, uint64_t vm, uint64_t fiche, Q4 *q) {   // de l'entité qui porte ce composant
    const uint64_t e = bonne(fiche) ? entite_de(fiche) : 0;
    if (!e) return 0;
    const Valeur a = valeur_entite(e);
    Valeur r;
    moteur(c, F_ROTATION, vm, &a, &r);
    memcpy(q, r.o, sizeof *q);
    return r.o[16] == 7 && fabsf(q_scalaire(*q, *q) - 1) < 0.02f;
}

// (essais) Jusqu'où cockpit_place est allée, quand cela change : rien de tout cela ne se voit autrement, sinon par des instruments à côté.
static uint64_t g_place_ns;   // la dernière fois que le vaisseau était celui du joueur
static void dire_place(int vu, int un_autre) {
    static int avant = -1, dites;
    const uint64_t ns = maintenant_ns();
    if (!g_place_ns) g_place_ns = ns;
    if (un_autre && ns - g_place_ns < 2000000000u) return;   // celui d'un équipier ; mais aucun n'est celui du joueur ?
    if (vu == avant || (un_autre && avant >= 1 << 10) || dites >= 80) return;
    avant = vu, dites++;
    if (un_autre) api->log("cockpit: place: no controller leads to the player's own ship (this one: %s)", vu & 1 << 10 ? "another ship's state" : "no state");
    else api->log("cockpit: place: camera inside %d, view inside %d, camera script %d, ship model %d, its rotation %d, the eye's %d, camera named %d, found %d, drawn %d %d", vu & 1, vu >> 1 & 1, vu >> 2 & 1,
                  vu >> 3 & 1, vu >> 4 & 1, vu >> 5 & 1, vu >> 6 & 1, vu >> 7 & 1, vu >> 8 & 1, vu >> 9 & 1);
}
// Avant que l'Arwing vole : la caméra de cette étape sera-t-elle à l'œil du pilote ? Elle suit ce que le jeu a noté à la précédente.
static int cockpit_dedans(SarCpu *c, uint64_t vm, uint64_t moi) {
    const uint64_t cam = objet_lie(c, vm, moi, 0x130, NULL);
    return est_type(cam, TYPE_CAMERA) && lire_o(cam + 0xe9) & 1;
}
// Après : moi, le contrôleur de l'Arwing ; dedans : ce que cockpit_dedans en a dit.
static void cockpit_place(SarCpu *c, uint64_t vm, uint64_t moi, int dedans) {
    uint64_t fiche = 0, modele = 0;
    const uint64_t etat = objet_lie(c, vm, moi, 0xa0, &fiche);
    if (!etat || fiche != atomic_load(&g_etat_joueur)) {
        if (g_trace && atomic_load(&g_etat_joueur)) dire_place(etat ? 1 << 10 : 1 << 11, 1);
        return;
    }
    g_place_ns = maintenant_ns();
    Valeur v;
    moteur(c, F_TEMPS, vm, NULL, &v);
    if (!(reel(&v) > 0)) return;   // il n'a pas bougé
    Valeur vcam;
    const uint64_t cam = lien(c, vm, moi, 0x130, &vcam) ? objet_du(&vcam) : 0;
    atomic_store(&g_cam_joueur, cam ? fiche_du(&vcam) : 0);
    Pose_vue p = {.ns = maintenant_ns(), .q = {0, 0, 0, 1}, .champ = 45, .dedans = dedans && vue_interieure(etat, cam)};
    uint64_t camera = 0;
    int vu = dedans | vue_interieure(etat, cam) << 1 | (cam != 0) << 2;   // (essais) jusqu'où l'on est allé
    Q4 q = {0, 0, 0, 1}, oeil_q;
    if (p.dedans && objet_lie(c, vm, moi, 0x298, &modele) && (vu |= 1 << 3, 1) && rotation(c, vm, modele, &q)) {
        vu |= 1 << 4;
        // Ce que le script vient d'écrire n'est encore que dans la copie de ce fil : seul le moteur le voit. Il y manque les secousses.
        propriete(c, vm, &vcam, P_OEIL_Q, &v);
        memcpy(&oeil_q, v.o, sizeof oeil_q);
        if (v.o[16] == 7 && fabsf(q_scalaire(oeil_q, oeil_q) - 1) < 0.02f) p.q = q_fois(q_inverse(oeil_q), q), vu |= 1 << 5;
        // En tonneau, le vaisseau tourne autour d'un axe qui passe sous lui, l'œil du pilote non : de combien l'intérieur s'en écarterait.
        V3 oeil_v, ici;
        propriete(c, vm, &vcam, P_OEIL, &v);
        memcpy(&oeil_v, v.o, sizeof oeil_v);
        if (v.o[16] == 6 && position(c, vm, entite_de(modele), &ici)) {
            const V3 e = plus(q_tourner(q_inverse(q), moins(oeil_v, ici)), v3(-49.638206f, 0, -7.5805998f));
            prendre();
            g_tonneau.ns = p.ns, g_tonneau.e = norme(e) < 8 ? e : v3(0, 0, 0);   // plus : ce n'est pas lui
            rendre();
        }
        const uint64_t constantes = lire64(cam + 0x30);
        if (bonne(constantes)) {
            memcpy(&v, sar_guest_ptr(constantes + 0x48), sizeof v);
            vu |= (v.o[16] == 0x12) << 6;
            const uint64_t o = v.o[16] == 0x12 && resoudre(c, vm, cam, &v) ? objet_du(&v) : 0;
            if (o) camera = fiche_du(&v), vu |= 1 << 7 | (lire_o(o + 0x60) & 1) << 8 | (lire_o(o + 0x70) & 1) << 9;
        }
    }
    if (g_trace) dire_place(vu, 0);
    atomic_store(&g_lentille, jeton(camera));
    prendre();
    memmove(g_poses, g_poses + 1, ICI * sizeof *g_poses);
    if (q_scalaire(p.q, g_poses[ICI - 1].q) < 0) p.q = (Q4){-p.q.x, -p.q.y, -p.q.z, -p.q.w};
    g_poses[ICI] = p, g_navire.camera = camera, g_navire.q = q;
    rendre();
}
// L'intérieur des cinématiques est à une dizaine d'unités de l'œil, et le jeu coupe ce qui est plus près que son plan proche : le
// cockpit du jeu y échappe (il a sa propre projection), pas lui. Le temps que cette caméra se dessine, le sien passe à une unité.
// 0 : le jeu y met celui de tout le niveau (0xb5548a0), comme pour le plan lointain.
static void dessiner_de_pres(SarCpu *c, uint64_t vm, uint64_t moi) {
    float plans[2];
    uint8_t *const siens = sar_guest_ptr(moi + 0x62);
    const uint8_t avant = *siens;
    const float pres[2] = {1, avant & 1 ? lire_f(moi + 0x50) : 0};
    if (g_trace) {
        static uint64_t dernier;
        const uint64_t ns = maintenant_ns(), app = lire64(vm + 0x30), p = bonne(app) ? lire64(app + 0x1af0) : 0;
        if (ns - dernier > 5000000000u) {
            api->log("cockpit camera: near plane 1; its own (%d) %.2f to %.0f, the level's %.2f to %.0f", avant, lire_f(moi + 0x4c), lire_f(moi + 0x50), bonne(p) ? lire_f(p + 0x840d90) : 0, bonne(p) ? lire_f(p + 0x840d94) : 0);
            dernier = ns;
        }
    }
    memcpy(plans, sar_guest_ptr(moi + 0x4c), sizeof plans);
    memcpy(sar_guest_ptr(moi + 0x4c), pres, sizeof pres), *siens = 1;
    api->call_original(c);
    memcpy(sar_guest_ptr(moi + 0x4c), plans, sizeof plans), *siens = avant;
}
static void film_filmer(SarCpu *c, uint64_t vm, uint64_t moi);   // film.h
// La caméra du jeu se dessine (local_projection_camera, draw) : sa place exacte, secousses comprises, remplace celle du script.
static void sur_camera(SarCpu *c) {
    uint64_t vm, camera, garde[31];
    Q4 navire, q = {0, 0, 0, 1};
    const uint64_t moi = instance(c->x[0], &vm);
    prendre();
    camera = g_navire.camera, navire = g_navire.q;
    rendre();
    if (moi && camera && !(g_sans & SANS_CAMERA) && cockpit_voulu() && lire64(moi + 8) == camera && lire_o(moi + 0x60) & 1 && lire_o(moi + 0x70) & 1) {
        memcpy(garde, c->x, sizeof garde);
        const float champ = lire_f(moi + 0x44);
        const V3 attendu = v3(-45.5f, 0, 10), e = q_tourner(q_inverse(navire), lire_v(moi + 0x74));   // l'œil, vu du vaisseau : toujours là, ou ce n'est pas elle
        const int bon = norme(moins(e, attendu)) < 0.5f && champ > 10 && champ < 120 && rotation(c, vm, camera, &q);
        Q4 script = {0};
        V3 o = v3(0, 0, 0), ici;
        if (bon) {
            q = q_fois(q_inverse(q), navire);
            // le décor, et l'intérieur détaillé avec lui, sont vus de l'œil déplacé par les secousses ; le cockpit du jeu, non.
            // +0xa8 : le vaisseau, d'où le script a placé la caméra, qui porte les secousses
            const uint64_t f = atomic_load(&g_cam_joueur), cam = bonne(f) ? objet_de(f, lire_i(f + 0x40)) : 0;
            if (est_type(cam, TYPE_CAMERA) && position(c, vm, entite_de(camera), &ici)) o = moins(q_tourner(q_inverse(navire), moins(ici, lire_v(cam + 0xa8))), attendu);
            const V3 brut = o;
            if (!(norme(o) < 6 && norme(o) > 0.05f)) o = v3(0, 0, 0);   // plus : ces deux places ne sont pas de la même étape ; moins : loin dans le niveau, un réel n'est pas plus fin
            if (g_trace) {
                static float pire;
                static uint64_t dit;
                const uint64_t t = maintenant_ns();
                if (norme(brut) > pire + 0.02f || t - dit > 5000000000u) api->log("cockpit shake: the eye is (%.3f, %.3f, %.3f) away from where the script put it", brut.x, brut.y, brut.z), pire = norme(brut), dit = t;
            }
            prendre();
            if (g_navire.camera == camera) {
                script = g_poses[ICI].q;
                if (q_scalaire(q, g_poses[ICI - 1].q) < 0) q = (Q4){-q.x, -q.y, -q.z, -q.w};
                g_poses[ICI].q = q, g_poses[ICI].champ = champ, g_poses[ICI].o = o, g_navire.camera = 0;   // une fois par étape
            }
            rendre();
        }
        if (!bon) q = (Q4){0, 0, 0, 1};
        if (g_trace) {
            static uint64_t dernier;
            static unsigned n, refus;
            const uint64_t ns = maintenant_ns();
            n++, refus += !bon;
            if (ns - dernier > 1000000000u) {
                api->log("cockpit camera: %u draws, %u refused, eye (%.2f, %.2f, %.2f), field %.2f, turned (%.4f, %.4f, %.4f, %.4f), by the script (%.4f, %.4f, %.4f, %.4f)", n, refus, e.x, e.y, e.z,
                         champ, q.x, q.y, q.z, q.w, script.x, script.y, script.z, script.w);
                dernier = ns, n = refus = 0;
            }
        }
        memcpy(c->x, garde, sizeof garde);
    }
    if (moi && atomic_load(&g_fiche_corps) && atomic_load(&g_lentille) == jeton(lire64(moi + 8))) dessiner_de_pres(c, vm, moi);
    else api->call_original(c);
    if (!moi || !film_tient(maintenant_ns())) return;
    memcpy(garde, c->x, sizeof garde);
    film_filmer(c, vm, moi);
    memcpy(c->x, garde, sizeof garde);
}
// La place à montrer maintenant. Les valeurs d'une étape décrivent l'état qui la suit, et l'image a une étape de retard, plus le
// temps de la fabriquer : elle glisse de l'avant-dernière à la dernière (voir suite_lire, qui décrit l'état d'avant), ou entre
// deux plus anciennes si l'image tarde. 0 : dehors.
static int pose_lire(const Pose_vue p[POSES], uint64_t t, Q4 *q, float *champ, V3 *o) {
    if (!frais(t, p[ICI].ns)) return 0;
    const int64_t u = (int64_t)t - g_retard_image;
    int i = ICI;
    while (i > 1 && u < (int64_t)p[i].ns && p[i - 2].ns) i--;
    const Pose_vue *a = &p[i - 1], *b = a;
    const uint64_t pas = p[i].ns - a->ns;
    float k = 0;
    if (a->ns && pas && pas < 250000000u) b = &p[i], k = borne((float)(u - (int64_t)b->ns) / (float)pas, 0, 1);
    if (!b->dedans) return 0;      // il en sort : aussitôt
    if (!a->dedans) a = b;         // il y entre : la caméra y est d'un coup
    const Q4 r = {a->q.x + (b->q.x - a->q.x) * k, a->q.y + (b->q.y - a->q.y) * k, a->q.z + (b->q.z - a->q.z) * k, a->q.w + (b->q.w - a->q.w) * k};
    const float n = sqrtf(q_scalaire(r, r));
    if (!(n > 0.1f)) return 0;
    *q = (Q4){r.x / n, r.y / n, r.z / n, r.w / n}, *champ = a->champ + (b->champ - a->champ) * k, *o = plus(a->o, fois(moins(b->o, a->o), k));
    return 1;
}

// --------------------------------------------------------------------------------------------------------- le modèle du cockpit

// arwing_reflect_cockpit choisit à chaque étape lequel des deux modèles se voit : le vaisseau, ou le cockpit. Ici, juste après
// lui : le tableau de bord remonté, pour que ses écrans soient dans l'image ; ou, à la place du cockpit, le vaisseau lui-même, dont
// l'intérieur est plus détaillé (fait pour les cinématiques) et entoure la même caméra. Le jeu retrouve tout comme il l'a laissé.

static void ecrire_booleen(SarCpu *c, uint64_t vm, const Valeur *m, int p, int oui) {
    const Valeur v = valeur(3, &oui, 1);
    ecrire(c, vm, m, p, &v);
}
static void ecrire_niveau(SarCpu *c, uint64_t vm, const Valeur *m, int32_t n) {
    const Valeur v = valeur(1, &n, 4);
    ecrire(c, vm, m, P_NIVEAU, &v);
}
static void ecrire_pivot(SarCpu *c, uint64_t vm, const Valeur *m, V3 p) {
    const Valeur v = valeur(6, &p, sizeof p);
    ecrire(c, vm, m, P_PIVOT, &v);
}
static V3 ecart_tonneau(uint64_t ns, float *age_ms) {
    prendre();
    const uint64_t quand = g_tonneau.ns;
    const V3 e = g_tonneau.e;
    rendre();
    *age_ms = quand ? (float)(int64_t)(ns - quand) * 1e-6f : -1;
    return frais(ns, quand) ? e : v3(0, 0, 0);
}
static void sur_modeles(SarCpu *c) {
    static const float kHausses[] = {0, 0.9f, 1.3f}, kHaussesDetail[] = {0, 0.4f, 0.9f};   // le détaillé a son pupitre plus haut : relevé autant, il couvrirait le réticule
    static struct { uint64_t fiche, ns; int32_t gen; } a_nous;   // l'objet de ce script dont les modèles sont changés : celui du joueur ; quand il a été vu
    static int echange;                                      // le vaisseau se voit à la place du cockpit
    static float hausse;                                     // de combien le tableau de bord est remonté
    uint64_t vm, garde[31];
    const uint64_t moi = instance(c->x[0], &vm), fiche = moi ? lire64(moi + 8) : 0;
    const int interieur = hud && reglage(R_INTERIEUR), ecrans = hud && reglage(R_COCKPIT);
    prendre();
    const int sien = fiche && a_nous.fiche == fiche && a_nous.gen == lire_i(fiche + 0x40), autre = !sien && a_nous.fiche && frais(maintenant_ns(), a_nous.ns);
    rendre();
    if (!fiche || autre || (!interieur && !ecrans && !sien)) {   // autre : un second joueur, vu de l'intérieur lui aussi
        api->call_original(c);
        return;
    }
    Valeur m[2] = {{{0}}, {{0}}}, v;   // le vaisseau, le cockpit
    memcpy(garde, c->x, sizeof garde);
    const Liste l = liste(moi, 0x50);
    int bons = l.n == 2;
    for (int k = 0; k < 2 && bons; k++) memcpy(&m[k], sar_guest_ptr(l.valeurs + 24u * (uint32_t)k), sizeof m[k]), bons = m[k].o[16] == 0x12 && resoudre(c, vm, moi, &m[k]) && objet_du(&m[k]);
    memcpy(c->x, garde, sizeof garde);
    api->call_original(c);
    if (g_trace) {
        static int avant = -1, dites;
        const int k = l.n << 16 | m[0].o[16] << 8 | m[1].o[16];
        if (!bons && k != avant && dites < 20) avant = k, dites++, api->log("cockpit: models: not read (%d in the list, kinds %02x and %02x)", l.n, m[0].o[16], m[1].o[16]);
        else if (bons) avant = -1;
    }
    if (!bons) return;
    memcpy(garde, c->x, sizeof garde);
    propriete(c, vm, &m[1], P_VISIBLE, &v);
    const int vu = v.o[16] == 3 && v.o[0] & 1;   // seulement pour le vaisseau d'un joueur, vu de l'intérieur
    if (sien && echange && !vu) {
        // Le script du jeu choisit les deux d'un coup, mais pas toujours : en pause, il laisse tout, et nous aussi ; pendant une
        // cinématique qui montre ou cache le vaisseau elle-même, il se tait, et ce modèle doit lui être rendu tel qu'elle le veut.
        moteur(c, F_TEMPS, vm, NULL, &v);
        if (!(reel(&v) > 0)) {
            memcpy(c->x, garde, sizeof garde);
            return;
        }
    }
    if (vu || sien) {
        const float h = vu && ecrans ? kHausses[reglage(R_HAUSSE)] : 0;
        const int entre = !sien;
        if (entre) echange = 0, hausse = 0;
        prendre();
        a_nous.fiche = vu ? fiche : 0, a_nous.gen = lire_i(fiche + 0x40), a_nous.ns = maintenant_ns();
        rendre();
        V3 pivot = v3(1, 0, h);
        float vieux;
        const V3 tonneau = ecart_tonneau(maintenant_ns(), &vieux);
        if (h != hausse) ecrire_pivot(c, vm, &m[1], pivot), hausse = h;
        const int avant = echange;
        if (vu && interieur) {
            pivot = v3(1, 0, 1.8f + (ecrans ? kHaussesDetail[reglage(R_HAUSSE)] : 0));
            ecrire_pivot(c, vm, &m[0], plus(pivot, tonneau)), ecrire_booleen(c, vm, &m[0], P_A_PIVOT, 1);
            ecrire_booleen(c, vm, &m[0], P_VISIBLE, 1), ecrire_booleen(c, vm, &m[1], P_VISIBLE, 0);
            ecrire_niveau(c, vm, &m[0], g_niveau);   // les autres n'ont pas d'intérieur, et le jeu en prend un quand il vole
            atomic_store(&g_fiche_corps, jeton(fiche_du(&m[0])));
            echange = 1;
        } else if (echange) {   // le jeu a déjà choisi le modèle à montrer
            ecrire_pivot(c, vm, &m[0], v3(0, 0, 0)), ecrire_booleen(c, vm, &m[0], P_A_PIVOT, 0), ecrire_niveau(c, vm, &m[0], -1);
            atomic_store(&g_fiche_corps, 0);
            echange = 0;
        }
        atomic_store(&g_noir, vu && ecrans ? jeton(fiche_du(&m[1])) : 0);
        prendre();
        g_modele.pivot = pivot, g_modele.corps = echange;
        rendre();
        if (g_trace) {
            static uint64_t dernier;
            const uint64_t ns = maintenant_ns();
            if (entre || !vu || avant != echange || ns - dernier > 2000000000u) {
                const uint64_t o = objet_du(&m[1]);
                const V3 p = lire_v(o + 0xd8), e = interieur && vu ? tonneau : v3(0, 0, 0);
                V3 ou = v3(0, 0, 0);
                position(c, vm, entite_de(fiche_du(&m[0])), &ou);
                api->log("cockpit model: shown %d, raised %.1f, detailed %d (level %d); its pivot (%.2f, %.2f, %.2f), the body off by (%.2f, %.2f, %.2f), read %.1f ms before, ship at (%.0f, %.0f, %.0f)", vu, h, echange, lire_i(objet_du(&m[0]) + 0x48), p.x, p.y, p.z, e.x, e.y, e.z, vieux, ou.x, ou.y, ou.z);
                dernier = ns;
            }
        }
    }
    memcpy(c->x, garde, sizeof garde);
}

// Les écrans du cockpit jouent des images en boucle, sans rapport avec le vaisseau. Aucun réglage de leur matière ne les éteint, mais
// chacun peut lire ses images à leur bord, qui est noir. Les fonctions sont celles du script du modèle, sur son propre fil.
static void lumiere(SarCpu *c, uint64_t x0, int f, const char *ou, const char *quoi, Valeur v) {
    const uint64_t mots[2] = {(uint64_t)(uintptr_t)ou, (uint64_t)(uintptr_t)quoi};
    const Valeur a[3] = {valeur(0xf, &mots[0], 8), valeur(0xf, &mots[1], 8), v};
    Valeur r = {{0}};
    c->x[8] = (uint64_t)(uintptr_t)&r;
    api->call(c, fonction(f), 2, x0, (uint64_t)(uintptr_t)a);
}
static void eteindre(SarCpu *c, uint64_t x0, int f) {
    static const char *const kOu[] = {"veh_cin_arwing_screen_ctr", "veh_cin_arwing_screen_rt", "veh_cin_arwing_screen_lf"};
    static const char *const kBornes[] = {"v_range", "graph_u_input_range", "graph_v_input_range"};
    const float bord[2] = {10, 11}, rien[2] = {0, 0};
    for (int e = 0; e < 3; e++) {
        for (int k = 0; k < 3; k++) lumiere(c, x0, f, kOu[e], kBornes[k], valeur(5, bord, 8));
        if (e) {
            lumiere(c, x0, f, kOu[e], "pie_chart_scale", valeur(4, rien, 4)), lumiere(c, x0, f, kOu[e], "pie_chart_rotation_speed", valeur(4, rien, 4));
            lumiere(c, x0, f, kOu[e], "pie_chart_uv_offset", valeur(5, rien, 8));
        }
        if (e == 2) lumiere(c, x0, f, kOu[e], "background_emissive", valeur(4, rien, 4));
    }
}
// La verrière, vue de dedans, est la porte (le verre du dehors ne se voit que du dehors). Elle garde le plus fort de quatre voiles
// noirs : le sien, ses bords assombris, la crasse et les rayures. Sans les bords, elle retient encore plus de la moitié du jour le long
// des montants. Ses reflets s'ajoutent par-dessus : sa couleur est ce qu'elle renvoie de face, sa rugosité éteint ceux de biais.
static void eclaircir(SarCpu *c, uint64_t x0, int f) {
    static const char kOu[] = "veh_cin_arwing_door_interior";
    static const char *const kVoiles[] = {"opacity", "glass_edge_darkening", "grime_opacity_mult", "scratch_opacity"};
    const float rien = 0, mat = 10;
    const V3 noir = {0, 0, 0};
    for (int k = 0; k < 4; k++) lumiere(c, x0, f, kOu, kVoiles[k], valeur(4, &rien, 4));
    lumiere(c, x0, f, kOu, "albedo", valeur(6, &noir, sizeof noir)), lumiere(c, x0, f, kOu, "roughness_mult", valeur(4, &mat, 4));
}
// Chaque étape d'un modèle. voulu : celui à changer ; *fait : celui qui l'est, *noir : ses écrans aussi. Rendu juste avant que le
// script du modèle passe : il remet alors ses propres lumières. Les écrans ne sont éteints que si les nôtres sont dessinés.
static void sur_matieres(SarCpu *c, uint64_t voulu, _Atomic uint64_t *fait, atomic_int *noir, int regler, int effacer, int corps) {
    uint64_t vm, garde[31];
    const uint64_t x0 = c->x[0], moi = instance(x0, &vm), lui = moi ? jeton(lire64(moi + 8)) : 0;
    const int eteints = atomic_load(&g_vifs) && reglage(R_COCKPIT) && !(g_sans & SANS_NOIR);
    memcpy(garde, c->x, sizeof garde);
    if (lui && lui == atomic_load(fait) && (lui != voulu || (atomic_load(noir) && !eteints))) {
        Valeur r = {{0}};
        c->x[8] = (uint64_t)(uintptr_t)&r;
        api->call(c, fonction(effacer), 2, x0, (uint64_t)(uintptr_t)&r);
        atomic_store(fait, 0);
        memcpy(c->x, garde, sizeof garde);
        if (g_trace) api->log("cockpit: the lights of %s are the game's again", corps ? "the body" : "the cockpit");
    }
    api->call_original(c);
    if (!lui || lui != voulu || (!corps && !eteints)) return;
    memcpy(garde, c->x, sizeof garde);
    if (corps) eclaircir(c, x0, regler);
    if (eteints) eteindre(c, x0, regler);
    atomic_store(noir, eteints);
    if (g_trace && atomic_load(fait) != lui) api->log("cockpit: the lights of %s are ours", corps ? "the body" : "the cockpit");
    atomic_store(fait, lui);
    memcpy(c->x, garde, sizeof garde);
}
static void sur_lampes(SarCpu *c) {   // arwing_relative_cockpit, tick
    static _Atomic uint64_t fait;
    static atomic_int noir;
    sur_matieres(c, hud && reglage(R_COCKPIT) ? atomic_load(&g_noir) : 0, &fait, &noir, F_LUMIERE, F_SANS_LUMIERE, 0);
}
static void sur_corps(SarCpu *c) {    // arwing_model, late_tick ; en pause, l'option éteinte, il reste montré : ses matières aussi
    static _Atomic uint64_t fait;
    static atomic_int noir;
    sur_matieres(c, atomic_load(&g_fiche_corps), &fait, &noir, F_LUMIERE_CORPS, F_SANS_LUMIERE_CORPS, 1);
}

// ------------------------------------------------------------------------------------------------------------------ à l'écran

static void cockpit_dessiner(const SarHudCanvas *c, const Montre *m, uint64_t ns) {
    static Instruments i;   // un seul fil
    static uint64_t avant;
    static float allume, milieu;
    const float dt = avant ? borne((float)(ns - avant) * 1e-9f, 0, 0.1f) : 0;
    Pose_vue p[POSES];
    Vue v = kVueDuJeu;
    avant = ns;
    prendre();
    const uint64_t quand = g_cockpit.ns;
    if (frais(ns, quand)) i = g_cockpit.i;
    memcpy(p, g_poses, sizeof p);
    v.pivot = g_modele.pivot, v.corps = g_modele.corps;
    rendre();
    if (!cockpit_voulu() || !frais(ns, quand) || (p[ICI].ns && !pose_lire(p, ns, &v.q, &v.champ, &v.ecart))) {
        allume = 0;
        return;
    }
    allume = fminf(1, allume + dt / 0.25f);
    milieu = borne(milieu + (i.radio ? -dt / 0.15f : dt / 0.35f), 0, 1);
    i.ralenti = !reglage(R_RALENTI) || !g_ralenti_sur ? 0 : m->actif ? 2 : 1, i.reserve = m->sans_fin ? 1 : m->reserve;
    tableau_dessiner(c, &i, &v, reglage(R_COCKPIT) ? allume : 0, milieu, reglage(R_VISEUR) && i.permis ? allume : 0);
}
#endif
