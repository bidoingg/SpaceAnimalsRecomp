// Extension « hud » des greffons (plugin/sar_hud.h) : ce qu'un mod montre, fait sentir et fait entendre par-dessus la
// partie. Le greffon a sa table par plugin.cpp ; le reste de l'hôte vient chercher ici ce qu'il doit ajouter.
#pragma once
#include "data_zip.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct ImDrawList;

namespace hos {
namespace hud {

// plugin.cpp : la table du greffon g, nul si ce n'est pas « hud » 1 ; oublier : greffon refusé, rien de lui ne reste
const void* extension(int g, const char* nom, uint32_t version);
void oublier(int g);
// svc_fs.cpp : les variables du moteur demandées ; la liste est ensuite fermée (le moteur a lu son fichier)
std::vector<std::pair<std::string, std::string>> variables_moteur();
// svc_fs.cpp : les fichiers de data.zip remplacés ; la liste est ensuite fermée, et vidée
std::vector<data_zip::Entree> fichiers_du_jeu();

// ---- présentation (fil qui présente)
void image_du_jeu(int x, int y, int l, int h);   // vk_render.cpp : place de l'image du jeu dans la fenêtre
bool a_dessiner();                               // menu.cpp : un greffon a demandé à être montré
void dessiner(ImDrawList* d, float l, float h);  // menu.cpp : appelle les greffons, sous garde
// vk_render.cpp : un mod a coupé les bandes noires des cinématiques
bool bandes_coupees();

// ---- input.cpp : la secousse en cours, ajoutée à la vibration du jeu (la plus forte des deux) ; la sorte de la dernière
// manette utilisée (SAR_HUD_PAD_*)
void secousse(float* basse, float* haute);
void manette(int sorte);

// ---- hle_audio.cpp, fil du son : ajoute les sons en cours à n trames de ch canaux
void mixer(float* sortie, uint32_t n, uint32_t ch);

}  // namespace hud
}  // namespace hos
