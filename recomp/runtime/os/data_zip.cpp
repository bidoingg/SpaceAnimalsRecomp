// Entrées de data.zip remplacées par des mods : voir data_zip.h.
#include "data_zip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace hos {
namespace data_zip {
namespace {

constexpr size_t kMorceau = 0x10000;

template <class T>
T lire(const uint8_t* p) {
    T v;
    memcpy(&v, p, sizeof v);
    return v;
}
template <class T>
void ecrire(uint8_t* p, T v) { memcpy(p, &v, sizeof v); }

std::string nom_entree(const std::string& chemin) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned char c : chemin) h = (h ^ c) * 0x100000001b3ull;
    char s[17];
    snprintf(s, sizeof s, "%llx", (unsigned long long)h);
    return s;
}

// Un bloc LZ4 : la recherche la plus simple (une seule place par empreinte), pour de petits fichiers écrits au démarrage.
// Règles du format : la dernière copie commence au moins 12 octets avant la fin, et les 5 derniers sont des littéraux.
void lz4(const uint8_t* s, size_t n, std::vector<uint8_t>& o) {
    std::vector<int32_t> vus(4096, -1);
    size_t ecrit = 0;   // premier octet pas encore écrit
    auto longueur = [&](size_t l) {
        for (; l >= 255; l -= 255) o.push_back(255);
        o.push_back((uint8_t)l);
    };
    auto sequence = [&](size_t fin, size_t recul, size_t copie) {   // littéraux jusqu'à fin, puis la copie (0 : aucune)
        const size_t l = fin - ecrit, m = copie ? copie - 4 : 0;
        o.push_back((uint8_t)(std::min<size_t>(l, 15) << 4 | std::min<size_t>(m, 15)));
        if (l >= 15) longueur(l - 15);
        o.insert(o.end(), s + ecrit, s + fin);
        if (copie) {
            o.push_back((uint8_t)recul), o.push_back((uint8_t)(recul >> 8));
            if (m >= 15) longueur(m - 15);
        }
        ecrit = fin + copie;
    };
    for (size_t i = 0; i + 12 <= n;) {
        const uint32_t v = lire<uint32_t>(s + i);
        int32_t& place = vus[v * 2654435761u >> 20];
        const int32_t j = place;
        place = (int32_t)i;
        if (j < 0 || i - (size_t)j > 0xFFFF || lire<uint32_t>(s + j) != v) {
            i++;
            continue;
        }
        size_t c = 4;
        while (i + c < n - 5 && s[j + c] == s[i + c]) c++;
        sequence(i, i - (size_t)j, c);
        i += c;
    }
    sequence(n, 0, 0);
}

// Un contenu en morceaux LZ4 : pour chaque tranche de 64 Kio, la taille du bloc (u32), puis le bloc
std::vector<uint8_t> morceaux(const std::vector<uint8_t>& d) {
    std::vector<uint8_t> o;
    for (size_t p = 0; p < d.size(); p += kMorceau) {
        const size_t debut = o.size();
        o.resize(debut + 4);
        lz4(d.data() + p, std::min(kMorceau, d.size() - p), o);
        ecrire(&o[debut], (uint32_t)(o.size() - debut - 4));
    }
    return o;
}

}  // namespace

uint64_t taille_index(const uint8_t e[kEntete]) {
    if (memcmp(e, "VZIP", 4)) return 0;
    return kEntete + (uint64_t)lire<uint32_t>(e + 4) * kFiche + lire<uint32_t>(e + 8);
}

std::vector<const Entree*> remplacer(std::vector<uint8_t>& index, uint64_t taille, const std::vector<Entree>& entrees,
                                     std::vector<uint8_t>& suite) {
    std::vector<const Entree*> absentes;
    const size_t n = lire<uint32_t>(&index[4]), noms = kEntete + n * kFiche;
    auto fiche = [&](size_t i) { return &index[kEntete + i * kFiche]; };
    // les fiches d'origine : une entrée remplacée deux fois se retrouve encore à sa place dans l'archive
    std::vector<uint64_t> places(n);
    for (size_t i = 0; i < n; i++) places[i] = lire<uint64_t>(fiche(i) + 8);
    for (const Entree& e : entrees) {
        const std::string nom = nom_entree(e.chemin);
        size_t i = 0;
        for (; i < n; i++) {
            const uint64_t p = noms + (uint64_t)lire<uint32_t>(fiche(i));
            if (p + nom.size() < index.size() && !memcmp(&index[p], nom.c_str(), nom.size() + 1)) break;
        }
        if (i == n) {
            absentes.push_back(&e);
            continue;
        }
        // La forme de l'entrée d'origine est gardée quand elle est en morceaux, sauf pour un contenu que LZ4 ne réduit pas
        // (aucune entrée du jeu n'est en morceaux plus gros que son contenu)
        std::vector<uint8_t> dedans;
        uint32_t forme = lire<uint32_t>(fiche(i) + 0x20);
        if (forme) dedans = morceaux(e.octets);
        if (!forme || dedans.size() >= e.octets.size()) forme = 0, dedans = e.octets;
        suite.resize(suite.size() + (size_t)(-(taille + suite.size()) & 15));
        const uint64_t place = taille + suite.size();
        suite.insert(suite.end(), dedans.begin(), dedans.end());
        for (size_t k = 0; k < n; k++)
            if (places[k] == places[i]) {
                ecrire<uint64_t>(fiche(k) + 8, place);
                ecrire<uint64_t>(fiche(k) + 0x10, dedans.size());
                ecrire<uint64_t>(fiche(k) + 0x18, e.octets.size());
                ecrire<uint32_t>(fiche(k) + 0x20, forme);
            }
    }
    return absentes;
}

}  // namespace data_zip
}  // namespace hos
