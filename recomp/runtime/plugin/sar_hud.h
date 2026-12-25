// SpaceAnimalsRecomp plugin extension "hud", version 1: what a mod needs to answer the player over the game itself,
// with no menu open. Simple shapes drawn over the picture, a short rumble, short sounds, the black bars of the
// cutscenes, and engine variables. sar_plugin.h's SarPluginApi.extension("hud", 1) gives the table (NULL on a runtime
// without it: a mod then goes on without these, or declines). Implementation: runtime/os/hud_mods.cpp.
//
// Threads: every entry may be called from any thread and never waits. The draw callback runs on the present thread
// while the picture is being made: keep it short, call no guest code there. It runs guarded (an access violation, an
// illegal instruction or a division by zero in it ends it: the plugin draws nothing more until the next start).
#ifndef SAR_HUD_H
#define SAR_HUD_H

#include "sar_plugin.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SAR_HUD_EXT_NAME "hud"
#define SAR_HUD_VERSION 1

// What the draw callback gets. Positions are pixels of the game's picture (its black borders, when the window has
// another shape, are not part of it), origin top left. Colours are 0xAABBGGRR, straight alpha. The shapes appear only
// if the callback returns. At most 1024 shapes and 16384 points per plugin and frame: the rest is left out.
typedef struct SarHudCanvas {
    uint32_t size;          // sizeof(SarHudCanvas) of the runtime
    uint32_t reserved;
    float width, height;    // the game's picture
    float scale;            // pixels per unit of a picture 1080 lines high
    float dt;               // seconds since this plugin's last frame drawn, 0.0001 to 0.1
    void (*line)(const struct SarHudCanvas *c, float x0, float y0, float x1, float y1, float thickness, uint32_t col);
    // n points as x, y pairs; closed: the last point joins the first
    void (*polyline)(const struct SarHudCanvas *c, const float *xy, int n, int closed, float thickness, uint32_t col);
    void (*fill)(const struct SarHudCanvas *c, const float *xy, int n, uint32_t col);   // a convex shape, either way round
    void (*circle)(const struct SarHudCanvas *c, float x, float y, float r, float thickness, uint32_t col);   // thickness 0: filled
    void (*text)(const struct SarHudCanvas *c, float x, float y, float px, uint32_t col, const char *utf8);   // centred on x, y
} SarHudCanvas;
typedef void (*SarHudDrawFn)(const SarHudCanvas *c, void *user);

typedef struct SarHudApi {
    uint32_t size;          // sizeof(SarHudApi) of the runtime: an entry is there when its offset is below size
    uint32_t version;

    // ---- the picture
    // The plugin's draw callback (one per plugin: a second call replaces it, NULL removes it). It is called for each
    // frame presented while show() lasts and the F1 menu is closed; nothing costs anything the rest of the time.
    void (*on_draw)(SarHudDrawFn draw, void *user);
    void (*show)(int milliseconds);   // from now; the longest request wins. 0: stop at once

    // ---- the controller
    // Adds a pulse to the game's own rumble: low and high frequency motors, 0 to 1, up to 1000 ms. The stronger of the
    // two is felt, and the player's rumble setting applies. A new pulse replaces the previous one unless weaker.
    void (*rumble)(float low, float high, int milliseconds);

    // ---- sound
    // Interleaved float samples, 48 kHz, 1 or 2 channels, up to 5 s, copied. A handle above 0, or 0 when refused
    // (32 sounds for all plugins).
    int (*sound_create)(const float *samples, uint32_t frames, uint32_t channels);
    // Plays it over the game's own mix (up to 16 at once), volume 0 to 1, pan -1 left to 1 right. 1 done, also when no
    // sound device is open (it is then left out).
    int (*sound_play)(int sound, float volume, float pan);

    // ---- the game
    // 0: the black bars at the top and bottom of the cutscenes are not drawn. 1 (the default): as on the console.
    // They stay away while any plugin asks for 0.
    void (*cutscene_bars)(int shown);
    // An engine variable ("eclipse.hud_show_mission_timer", "true") written in the file the engine reads at start; the
    // value is true, false or a number. Only from sar_plugin_init or on_game_loaded: 1 accepted, 0 too late or refused.
    // The runtime's own variables (render scale, dynamic resolution, DLSS, frame time, fog when it is off), RECOMP_CVARS
    // and a player's own variables file (romfs_override) win over it; the log says so.
    int (*engine_variable)(const char *name, const char *value);
} SarHudApi;

static inline const SarHudApi *sar_hud_get(const SarPluginApi *api) {
    if (api->size < offsetof(SarPluginApi, extension) + sizeof api->extension || !api->extension) return NULL;
    return (const SarHudApi *)api->extension(SAR_HUD_EXT_NAME, SAR_HUD_VERSION);
}

#ifdef __cplusplus
}
#endif

#endif
