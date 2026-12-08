#pragma once
// Markers step 3b (API v35): the game's own world map drawn into the canvases' MAP commands (a minimap), by the game's
// map canvas MapCanvasDraw (private docs/research/minimap_renderer_2026-11-12.md). Called on the UI thread just before
// the game closes doPlayStateUi() (on every UI pass, as the game's own map is): EMF opens a scope of its own (through the
// scope open's trampoline), sets that node's rect to the whole world's canvas rect, pushes a clip to the minimap's
// rect, draws, pops, restores the rect and closes the scope. Every read is guarded before the call; a fault inside it
// turns the map drawing off for the session. Client only.
#include <cstdint>
#include <string>

#include "core/hud_editor/hook.h"

namespace emf::core {

using MapCanvasFn = void (*)(void* scope, const void* view);
using UiPushClipFn = void (*)(void* layer, const float* rect, char intersect);
using UiPopClipFn = void (*)(void* layer);

// What the canvas reads in UiPlayData without a check of its own, per game build: the world's size (two floats) and
// the map's shader block. Build 1317040's UiPlayData grew before them (+0x35d0; private research
// build_1317040/hud_ui.md section 4).
struct MinimapLayout {
    uint32_t world_w, world_h, shader_block;
};
inline constexpr MinimapLayout kMinimap1287369{0x36e9d0, 0x36e9d4, 0x36e9f0};
inline constexpr MinimapLayout kMinimap1317040{0x371fa0, 0x371fa4, 0x371fc0};
// The layout on this known build's game exe (index into known_builds()), or null: the builds whose UiPlayData EMF did
// not read, the dedicated servers, an unknown build.
const MinimapLayout* minimap_layout(int build_index);

// Start-up: the functions and the build's layout (null: no map drawing on this build) and the UI frame context's
// global (read from MapCanvasDraw's code at +0x1e: mov r8, [rip + disp32]).
void minimap_draw_setup(MapCanvasFn canvas, UiPushClipFn push, UiPopClipFn pop, hud::OpenFn open, hud::CloseFn close,
                        const MinimapLayout* layout);
bool minimap_draw_ready();
// The UI thread, inside doPlayStateUi() just before its close.
void minimap_draw_in_play_ui();
std::string minimap_draw_status();  // for the log: on, off and why, or turned off after a fault
// EMF's overlay, every frame it shows the canvases (no console or settings, a world, the HUD): the game's map is drawn
// only while that was noted within kMinimapShownMs (so it hides with the rest of the panel).
constexpr uint64_t kMinimapShownMs = 250;
void minimap_note_shown(uint64_t now_ms);
bool minimap_shown_recently(uint64_t now_ms);
void minimap_shown_reset_for_tests();

}  // namespace emf::core
