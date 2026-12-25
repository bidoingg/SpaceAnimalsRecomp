// L'extension « hud » des greffons : voir hud_mods.h et plugin/sar_hud.h.
//
// Dessin : le rappel du greffon ne touche pas à Dear ImGui. Ses formes sont copiées (Toile), puis dessinées seulement
// si le rappel s'est terminé sans faute. Sons et secousse : un verrou chacun, tenu le temps d'une copie.
#include "hud_mods.h"

#include "garde.h"
#include "menu.h"
#include "menu_ui.h"
#include "plugin/sar_hud.h"
#include "ui_hote.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

namespace hos {
namespace hud {
namespace {

constexpr int kGreffons = 16;   // comme plugin.cpp
constexpr int kFormes = 1024, kPoints = 16384, kSons = 32, kVoix = 16;
constexpr uint32_t kTramesMax = 5 * 48000;

int64_t maintenant_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
// valeur d'un greffon : ni infinie ni « pas un nombre »
float borne(float v, float lo, float hi) { return std::isfinite(v) ? std::clamp(v, lo, hi) : lo; }

// ---------------------------------------------------------------- greffons
struct Greffe {
    SarHudDrawFn dessin = nullptr;
    void* user = nullptr;
    int64_t derniere = 0;   // dernière image dessinée (fil qui présente)
};
std::mutex g_mx;
Greffe g_gr[kGreffons];
std::array<std::atomic<int64_t>, kGreffons> g_fin{};   // montré jusqu'à (ms), 0 : non

template <int I>
void on_draw_g(SarHudDrawFn f, void* user) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_gr[I].dessin = f;
    g_gr[I].user = user;
}
template <int I>
void show_g(int ms) {
    std::atomic<int64_t>& fin = g_fin[I];
    if (ms <= 0) {
        fin.store(0, std::memory_order_relaxed);
        return;
    }
    const int64_t v = maintenant_ms() + std::min(ms, 3600 * 1000);
    int64_t avant = fin.load(std::memory_order_relaxed);
    while (avant < v && !fin.compare_exchange_weak(avant, v, std::memory_order_relaxed)) {}
}

// ---------------------------------------------------------------- secousse
std::mutex g_sec_mx;
float g_sec[2] = {0, 0};
int64_t g_sec_fin = 0;

void rumble(float basse, float haute, int ms) {
    basse = borne(basse, 0, 1), haute = borne(haute, 0, 1);
    const int64_t t = maintenant_ms();
    std::lock_guard<std::mutex> lk(g_sec_mx);
    if (t < g_sec_fin && std::max(g_sec[0], g_sec[1]) > std::max(basse, haute)) return;
    g_sec[0] = basse, g_sec[1] = haute;
    g_sec_fin = t + std::clamp(ms, 0, 1000);
}

// ---------------------------------------------------------------- sons
struct Son {
    std::vector<float> t;   // stéréo, entrelacé
};
struct Voix {
    int son = 0;            // 0 : libre
    uint32_t pos = 0;
    float g = 0, d = 0;
};
std::mutex g_son_mx;
std::vector<Son> g_sons;
Voix g_voix[kVoix];

int sound_create(const float* e, uint32_t trames, uint32_t canaux) {
    if (!e || !trames || trames > kTramesMax || canaux < 1 || canaux > 2) return 0;
    Son s;
    s.t.resize((size_t)trames * 2);
    for (uint32_t i = 0; i < trames; i++)
        for (uint32_t c = 0; c < 2; c++) {
            const float v = e[(size_t)i * canaux + (canaux == 2 ? c : 0)];
            s.t[(size_t)i * 2 + c] = std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f;
        }
    std::lock_guard<std::mutex> lk(g_son_mx);
    if (g_sons.size() >= (size_t)kSons) return 0;
    g_sons.push_back(std::move(s));
    return (int)g_sons.size();
}
int sound_play(int son, float volume, float pan) {
    volume = borne(volume, 0, 1), pan = std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f;
    std::lock_guard<std::mutex> lk(g_son_mx);
    if (son < 1 || son > (int)g_sons.size()) return 0;
    Voix* v = &g_voix[0];   // une voix libre, sinon la plus avancée
    for (Voix& x : g_voix) {
        if (!x.son) {
            v = &x;
            break;
        }
        if (x.pos > v->pos) v = &x;
    }
    *v = {son, 0, volume * std::min(1.0f, 1.0f - pan), volume * std::min(1.0f, 1.0f + pan)};
    return 1;
}

// ---------------------------------------------------------------- jeu
std::atomic<bool> g_bandes_coupees{false};
void cutscene_bars(int montrees) { g_bandes_coupees.store(!montrees, std::memory_order_relaxed); }

std::mutex g_var_mx;
bool g_var_fermees = false;
std::vector<std::pair<std::string, std::string>> g_var;
// Le fichier du moteur est du JSON : le nom et la valeur y entrent tels quels, d'où les caractères admis
bool simple(const char* t, const char* autres) {
    if (!t || !*t || strlen(t) > 127) return false;
    for (; *t; t++)
        if (!((*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z') || (*t >= '0' && *t <= '9') || strchr(autres, *t))) return false;
    return true;
}
int engine_variable(const char* nom, const char* valeur) {
    if (!simple(nom, "._") || !simple(valeur, ".-")) return 0;
    std::lock_guard<std::mutex> lk(g_var_mx);
    if (g_var_fermees) return 0;
    for (auto& v : g_var)
        if (v.first == nom) return v.second = valeur, 1;
    g_var.push_back({nom, valeur});
    return 1;
}

// ---------------------------------------------------------------- tables
template <int I>
SarHudApi table() {
    SarHudApi a{};
    a.size = sizeof a;
    a.version = SAR_HUD_VERSION;
    a.on_draw = on_draw_g<I>;
    a.show = show_g<I>;
    a.rumble = rumble;
    a.sound_create = sound_create;
    a.sound_play = sound_play;
    a.cutscene_bars = cutscene_bars;
    a.engine_variable = engine_variable;
    return a;
}
template <size_t... I>
std::array<SarHudApi, sizeof...(I)> tables(std::index_sequence<I...>) { return {{table<(int)I>()...}}; }
const std::array<SarHudApi, kGreffons> kTables = tables(std::make_index_sequence<kGreffons>{});

// ---------------------------------------------------------------- toile
struct Forme {
    enum { TRAIT, PLEIN, ROND, TEXTE } type;
    bool ferme = false;
    int debut = 0, n = 0;    // points, ou lettres d'un texte
    float x = 0, y = 0, e = 0, r = 0;
    uint32_t col = 0;
};
struct Toile {
    SarHudCanvas c;   // en tête : le greffon nous rend ce pointeur
    ImVec2 o;
    std::vector<Forme> formes;
    std::vector<ImVec2> pts;
    std::string lettres;
};
Toile& toile(const SarHudCanvas* c) { return *(Toile*)(void*)c; }
bool points(Toile& t, const float* xy, int n, Forme* f) {
    if (!xy || n < 2 || n > 512 || t.formes.size() >= (size_t)kFormes || t.pts.size() + n > (size_t)kPoints) return false;
    f->debut = (int)t.pts.size(), f->n = n;
    for (int i = 0; i < n; i++) {
        if (!std::isfinite(xy[2 * i]) || !std::isfinite(xy[2 * i + 1])) {
            t.pts.resize(f->debut);
            return false;
        }
        t.pts.push_back(ImVec2(t.o.x + xy[2 * i], t.o.y + xy[2 * i + 1]));
    }
    return true;
}
void c_polyline(const SarHudCanvas* c, const float* xy, int n, int ferme, float e, uint32_t col) {
    Forme f{Forme::TRAIT};
    f.ferme = ferme != 0, f.e = borne(e, 0.5f, 200), f.col = col;
    if (points(toile(c), xy, n, &f)) toile(c).formes.push_back(f);
}
void c_line(const SarHudCanvas* c, float x0, float y0, float x1, float y1, float e, uint32_t col) {
    const float xy[4] = {x0, y0, x1, y1};
    c_polyline(c, xy, 2, 0, e, col);
}
void c_fill(const SarHudCanvas* c, const float* xy, int n, uint32_t col) {
    Forme f{Forme::PLEIN};
    f.col = col;
    if (n >= 3 && points(toile(c), xy, n, &f)) toile(c).formes.push_back(f);
}
void c_circle(const SarHudCanvas* c, float x, float y, float r, float e, uint32_t col) {
    Toile& t = toile(c);
    if (!std::isfinite(x) || !std::isfinite(y) || !(r > 0) || r > 8192 || t.formes.size() >= (size_t)kFormes) return;
    Forme f{Forme::ROND};
    f.x = t.o.x + x, f.y = t.o.y + y, f.r = r, f.e = borne(e, 0, 200), f.col = col;
    t.formes.push_back(f);
}
void c_text(const SarHudCanvas* c, float x, float y, float px, uint32_t col, const char* s) {
    Toile& t = toile(c);
    if (!s || !std::isfinite(x) || !std::isfinite(y) || t.formes.size() >= (size_t)kFormes || t.lettres.size() > 32768) return;
    Forme f{Forme::TEXTE};
    f.debut = (int)t.lettres.size();
    t.lettres.append(s, strnlen(s, 1023));
    t.lettres.push_back('\0');
    f.x = t.o.x + x, f.y = t.o.y + y, f.r = borne(px, 4, 400), f.col = col;
    t.formes.push_back(f);
}

int g_ix = 0, g_iy = 0, g_il = 0, g_ih = 0;   // image du jeu dans la fenêtre (fil qui présente)

}  // namespace

// ---------------------------------------------------------------- interface (hud_mods.h)
const void* extension(int g, const char* nom, uint32_t version) {
    if (!nom || strcmp(nom, SAR_HUD_EXT_NAME) || version != SAR_HUD_VERSION || g < 0 || g >= kGreffons) return nullptr;
    return &kTables[(size_t)g];
}
void oublier(int g) {
    if (g < 0 || g >= kGreffons) return;
    std::lock_guard<std::mutex> lk(g_mx);
    g_gr[g] = {};
    g_fin[(size_t)g] = 0;
}
std::vector<std::pair<std::string, std::string>> variables_moteur() {
    std::lock_guard<std::mutex> lk(g_var_mx);
    g_var_fermees = true;
    return g_var;
}
bool bandes_coupees() { return g_bandes_coupees.load(std::memory_order_relaxed); }

void image_du_jeu(int x, int y, int l, int h) { g_ix = x, g_iy = y, g_il = l, g_ih = h; }

bool a_dessiner() {
    int64_t t = 0;
    for (auto& f : g_fin) {
        const int64_t fin = f.load(std::memory_order_relaxed);
        if (!fin) continue;
        if (!t) t = maintenant_ms();
        if (t < fin) return true;
    }
    return false;
}

void dessiner(ImDrawList* d, float l, float h) {
    const int64_t t = maintenant_ms();
    for (int g = 0; g < kGreffons; g++) {
        if (t >= g_fin[(size_t)g].load(std::memory_order_relaxed)) continue;
        Greffe gr;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            gr = g_gr[g];
            g_gr[g].derniere = t;
        }
        if (!gr.dessin) continue;
        const bool place = g_il > 0 && g_ih > 0;   // inconnue avant la première image du jeu : la fenêtre
        static Toile w;   // gardée d'une image à l'autre : ses tampons ne sont pas repris au tas
        w.formes.clear(), w.pts.clear(), w.lettres.clear();
        w.o = place ? ImVec2((float)g_ix, (float)g_iy) : ImVec2(0, 0);
        w.c = {};
        w.c.size = sizeof w.c;
        w.c.width = place ? (float)g_il : l;
        w.c.height = place ? (float)g_ih : h;
        w.c.scale = w.c.height / 1080.0f;
        w.c.dt = std::clamp((float)(t - gr.derniere) / 1000.0f, 0.0001f, 0.1f);
        w.c.line = c_line, w.c.polyline = c_polyline, w.c.fill = c_fill, w.c.circle = c_circle, w.c.text = c_text;
        struct Appel {
            SarHudDrawFn f;
            void* user;
        } a{gr.dessin, gr.user};
        FauteGardee faute;
        if (!garde_executer([](void* p) { ((Appel*)p)->f(&w.c, ((Appel*)p)->user); }, &a, &faute)) {
            logf("mod", "[%s] hud: %s at %s in its draw callback: it draws nothing more until the next start",
                 plugin_mod(g), nom_faute(faute.code), lieu_hote(faute.adresse).c_str());
            oublier(g);
            continue;
        }
        d->PushClipRect(w.o, ImVec2(w.o.x + w.c.width, w.o.y + w.c.height), true);
        for (const Forme& f : w.formes) switch (f.type) {
            case Forme::TRAIT: d->AddPolyline(&w.pts[f.debut], f.n, f.col, f.e, f.ferme ? ImDrawFlags_Closed : 0); break;
            case Forme::PLEIN: d->AddConvexPolyFilled(&w.pts[f.debut], f.n, f.col); break;
            case Forme::ROND:
                if (f.e > 0) d->AddCircle(ImVec2(f.x, f.y), f.r, f.col, 0, f.e);
                else d->AddCircleFilled(ImVec2(f.x, f.y), f.r, f.col);
                break;
            case Forme::TEXTE: {
                menu::ui::Ctx c{d, menu::ui::polices(), 1, l, h, false};
                menu::ui::texte_milieu_centre(c, c.f.gras, f.r, f.x, f.y, f.col, w.lettres.c_str() + f.debut);
                break;
            }
            }
        d->PopClipRect();
    }
}

void secousse(float* basse, float* haute) {
    std::lock_guard<std::mutex> lk(g_sec_mx);
    if (!g_sec_fin) return;
    if (maintenant_ms() >= g_sec_fin) {
        g_sec_fin = 0;
        return;
    }
    *basse = std::max(*basse, g_sec[0]);
    *haute = std::max(*haute, g_sec[1]);
}

void mixer(float* s, uint32_t n, uint32_t ch) {
    std::lock_guard<std::mutex> lk(g_son_mx);
    for (Voix& v : g_voix) {
        if (!v.son) continue;
        const std::vector<float>& t = g_sons[(size_t)v.son - 1].t;
        const uint32_t trames = (uint32_t)(t.size() / 2), m = std::min(n, trames - v.pos);
        for (uint32_t i = 0; i < m; i++) {   // deux premiers canaux : enceintes avant, en stéréo comme en 5.1
            s[ch * i] += t[2 * (size_t)(v.pos + i)] * v.g;
            s[ch * i + 1] += t[2 * (size_t)(v.pos + i) + 1] * v.d;
        }
        v.pos += m;
        if (v.pos >= trames) v = {};
    }
}

}  // namespace hud
}  // namespace hos
