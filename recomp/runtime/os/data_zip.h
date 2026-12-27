// data.zip, l'archive des ressources du jeu : entrées remplacées par des mods (hud_mods.h, game_file), sans toucher au
// fichier. svc_fs.cpp présente au jeu l'archive modifiée.
//
// Le moteur ne lit pas l'annuaire du zip, mais un index placé avant la première entrée : « VZIP », nombre de fiches (u32),
// taille des noms (u32) ; puis des fiches de 40 octets (position du nom, place des octets à +8, taille dans l'archive à
// +0x10, taille décodée à +0x18, forme à +0x20 : 1 pour des morceaux LZ4, 0 tels quels) ; puis les noms, chacun fini par
// un zéro : le FNV-1a 64 du chemin, en hexadécimal sans zéros de tête. Une entrée remplacée est ajoutée après la fin de
// l'archive, et sa fiche y mène (d'après Gyroship, crates/gpu/src/datazip.rs, GPL-3, qui déplace toutes les fiches de la
// même place ; ici, un seul fichier).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hos {
namespace data_zip {

constexpr size_t kEntete = 12, kFiche = 40;

struct Entree {
    std::string chemin;            // « data/game/ui/… », sans barre au début
    std::vector<uint8_t> octets;   // son nouveau contenu
    std::string mod;               // qui l'a demandé (journal)
};

// Taille de l'index, d'après les 12 premiers octets de l'archive ; 0 : ce n'en est pas un.
uint64_t taille_index(const uint8_t entete[kEntete]);

// Remplace dans l'index (les octets du début de l'archive) les fiches des entrées, et écrit dans `suite` ce qui vient après
// les `taille` octets de l'archive. Rend les entrées que l'index n'a pas, laissées de côté.
std::vector<const Entree*> remplacer(std::vector<uint8_t>& index, uint64_t taille, const std::vector<Entree>& entrees,
                                     std::vector<uint8_t>& suite);

}  // namespace data_zip
}  // namespace hos
