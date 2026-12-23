// Skip Checkpoint - a pause menu button for GTA VI 1.0.2.1 (offline story mode).
// Copyright (C) 2026 ywsav. All rights reserved. Not open source: see LICENSE.txt
//
// Closes the pause menu and sends the running mission the request behind the game's own Skip Checkpoint, the one it
// only offers after several fails. The game does the skip itself. No game code or file is changed.
//
// Works on VISE and on ViceHook (which runs VISE plugins), so it does not care which runner starts the game.
#include <vise.hpp>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "game.hpp"
#include "logic.hpp"
#include "panel_log.hpp"

#define SKIPCP_VERSION "0.2.1"

namespace {
constexpr uint16_t kMinHostMinor = 5;  // pause menu entries; ViceHook's host has the later parts too
constexpr uint64_t kSubmitEvent = 0xE220C2324E227F3C;   // SCRIPT::_SUBMIT_SCRIPT_EVENT
constexpr uint32_t kMenuOptionEvent = 0xD0BD8EBC;       // what the pause menu sends to a mission
constexpr uint64_t kSkipOption = 4;                     // 1 retry, 2 restart, 3 quit, 4 skip
constexpr char kLabel[] = "Skip Checkpoint";

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{}, hud{}, key{}, row{};
    int vh_row = 0;
    HANDLE once = nullptr;
    skipcp::Game game;
    bool confirm = true, panel_log = false;
    uint32_t hotkey = 0;
    std::wstring dir;
    // The only thing an idle frame looks at.
    std::atomic<bool> awake{false}, ready{false}, stopping{false};
    std::atomic<uint64_t> ticked{0}, closed_by_hud{0};
    uint64_t next = 0;
    int row_tries = 0;
    bool dead = false;
    std::mutex lock;  // guards the three below
    skipcp::Machine machine;
    std::string text;
    uint64_t text_until = 0;
    // panel log, render thread only
    bool was_open = false;
    int dumps = 0;
    uint64_t opened = 0;
};
State g;

uint64_t now_ms() { return GetTickCount64(); }
void logf(vise_log_level_t level, const char* f, ...) {
    char b[400];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof(b), f, v);
    va_end(v);
    g.host.log(level, std::string("[SkipCheckpoint] ") + b);
}
void say(const char* text, uint64_t ms = 4000) {  // caller holds g.lock
    g.text = text;
    g.text_until = now_ms() + ms;
    g.awake = true;
    logf(VISE_LOG_INFO, "%s", text);
}

// Any thread: reads one flag and moves the state machine, nothing else.
void picked() {
    if (!g.ready || g.stopping) return;
    std::lock_guard<std::mutex> hold(g.lock);
    g.ticked = now_ms();
    say(g.machine.select(now_ms(), g.game.mission_running(), g.confirm), skipcp::Machine::kConfirmMs);
}
int32_t VISE_CALL on_select(void*, vise_handle_t) { return picked(), 1; }
void on_vh_row(int, void*) { picked(); }
void VISE_CALL on_key(void*, uint32_t vk, int32_t down, uint32_t mods) {
    if (down && vk == g.hotkey && !(mods & VISE_KEY_MOD_REPEAT)) picked();
}

// ---- script tick only ----
int ask(uint64_t native, const int32_t* arg = nullptr) {  // 0, 1, or -1 when the call failed
    vise::NativeCall c;
    if (arg) c.push_i32(*arg);
    return g.host.invoke_native(native, c) == VISE_OK ? ((c.return_u32() & 0xFF) ? 1 : 0) : -1;
}
bool unsafe_moment() {
    // A check that can't be made counts as unsafe: no skip is better than a stuck mission.
    for (uint64_t native : {0x5729033625EDA6F2ull,    // ANIMSCENE::_IS_CUTSCENE_PLAYING
                            0x20D007B80AB8D37Full,    // CAMERA::IS_SCREEN_FADED_OUT
                            0x184772FFFD0C6410ull,    // CAMERA::IS_SCREEN_FADING_OUT
                            0x005D10DBF313339Cull,    // CAMERA::IS_SCREEN_FADING_IN
                            0xAD6886E212DF34E0ull})   // STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS
        if (ask(native) != 0) return true;
    vise::NativeCall me;
    if (g.host.invoke_native(0x26A8372BB81C7A4Full, me) != VISE_OK) return true;  // PLAYER::GET_PLAYER_INDEX
    const int32_t index = me.return_i32();
    return ask(0x98670C68D163C034ull, &index) != 0;  // PLAYER::IS_PLAYER_DEAD
}
// What the native is handed, laid out as the game's own objects: three references, each to something in this block.
struct SkipRequest {
    struct EventType {
        std::byte head[0x18]{};
        uint32_t number = kMenuOptionEvent;
        std::byte middle[0x54]{};
        uint16_t payload_bytes = sizeof(uint32_t);
        std::byte tail[0x1E]{};
    };
    struct TypeRef {
        uint64_t header[2]{};
        const EventType* target = nullptr;
        uint64_t spare = 0;
    };
    alignas(16) EventType type;
    alignas(16) TypeRef ref;
    alignas(16) uint64_t choice[2]{kSkipOption, 0};
    alignas(16) uint64_t receivers[2]{1, 0};  // the local player
};
static_assert(offsetof(SkipRequest::EventType, number) == 0x18 && offsetof(SkipRequest::EventType, payload_bytes) == 0x70);
static_assert(offsetof(SkipRequest::TypeRef, target) == 0x10);

bool submit_skip() {
    static SkipRequest request;  // stays valid in case the game reads it after the call
    request.ref.target = &request.type;
    const auto address = [](const void* p) { return reinterpret_cast<uint64_t>(p); };
    vise::NativeCall call;
    call.push_u64(address(request.choice));
    call.push_u64(address(&request.ref));
    call.push_u64(address(request.receivers));
    const vise_status_t result = g.host.invoke_native(kSubmitEvent, call);
    logf(VISE_LOG_INFO, "skip request sent from part %08X: %s", g.machine.before(), vise_status_name(result));
    return result == VISE_OK;
}

// Finds the game and adds the row. Tried again every second until both are there.
void set_up() {
    vise_target_image_info_v1 t{};
    t.size = sizeof(t);
    if (!g.ready) {
        if (g.host.target_image(&t) != VISE_OK || !t.base_address) return;
        if (t.coff_timestamp != skipcp::kBuildStamp || !g.game.open(t.base_address)) {
            g.dead = true;
            return logf(VISE_LOG_ERROR, "this game build is not 1.0.2.1 (stamp %08X), so the mod stays off", t.coff_timestamp);
        }
        g.ready = true;
    }
    if (vise_handle_valid(g.row) || g.vh_row) return;
    // The first 48 bytes are all that every host since ABI 1.5 knows.
    vise_pause_entry_desc_v1 d{};
    d.size = VISE_PAUSE_ENTRY_DESC_V15_SIZE;
    d.label = vise::view(kLabel);
    d.on_select = on_select;
    d.flags = VISE_PAUSE_ENTRY_FLAG_TOP_LEVEL;
    vise_status_t st = g.host.register_pause_entry(&d, &g.row);
    if (st != VISE_OK) d.flags = 0, st = g.host.register_pause_entry(&d, &g.row);  // older VISE, or the main list is full
    if (st == VISE_OK) return logf(VISE_LOG_INFO, d.flags ? "button added to the pause menu" : "button added (it may be under VISE Plugins)");
    g.row = {};
    // ViceHook runs VISE plugins but has pause rows of its own.
    using AddRow = int (*)(const char*, const char*, void (*)(int, void*), void*);
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
        if (const auto add = reinterpret_cast<AddRow>(reinterpret_cast<void*>(GetProcAddress(vh, "pauseRowAdd"))))
            g.vh_row = add(kLabel, "Go back and pick Skip Checkpoint once more within 8 seconds to skip. Then close the pause menu.", on_vh_row, nullptr);
    if (g.vh_row) return logf(VISE_LOG_INFO, "button added to the pause menu (ViceHook)");
    if (++g.row_tries == 10) logf(VISE_LOG_WARN, "no pause menu button on this loader (%s). Update it, or set Hotkey in SkipCheckpoint.ini", vise_status_name(st));
}

void VISE_CALL on_tick(void*, double) {
    if (!g.awake.load(std::memory_order_relaxed)) return;
    const uint64_t now = now_ms();
    if (now < g.next || g.stopping) return;
    g.next = now + 100;
    g.ticked = now;
    if (g.dead) return void(g.awake = false);
    const bool waiting = !g.ready || (!vise_handle_valid(g.row) && !g.vh_row && g.row_tries < 10);
    if (waiting) g.next = now + (g.ready ? 1000 : 250), set_up();
    if (!g.ready) return;

    bool close = false;
    {
        std::lock_guard<std::mutex> hold(g.lock);
        if (g.machine.phase() == skipcp::Phase::Idle) {
            if (!waiting && now >= g.text_until) g.awake = false;  // back to sleep
            return;
        }
        if (waiting) g.next = now + 100;
        skipcp::World w;
        w.mission = g.game.mission_running();
        w.pause_open = g.game.pause_open();
        w.part = g.game.part();
        w.busy = g.machine.phase() == skipcp::Phase::Settling && !w.pause_open && unsafe_moment();
        const uint32_t before = g.machine.before();
        const skipcp::Action a = g.machine.step(now, w);
        if (a.submit_skip && !submit_skip()) {
            g.machine.submit_failed();
            say("The skip request failed. Nothing was changed");
        }
        if (a.message) {
            say(a.message);
            logf(VISE_LOG_INFO, "part %08X -> %08X", before, w.part);
        }
        close = a.close_pause;
    }
    if (close && !g.game.close_pause()) {
        std::lock_guard<std::mutex> hold(g.lock);
        say("Close the pause menu to skip", 6000);
    }
}

// ---- drawing: no natives here ----
void draw_text(const vise_draw_api_v1* d, float x, float y, const std::string& text, float px, int32_t weight, const float (&c)[3], int32_t align) {
    if (d->size >= offsetof(vise_draw_api_v1, draw_text_px) + sizeof(void*) && d->draw_text_px)
        d->draw_text_px(d->ctx, x, y, vise::view(text), px, weight, c[0], c[1], c[2], 1.f, align);
    else if (d->draw_text)  // hosts before ABI 1.8
        d->draw_text(d->ctx, x, y, vise::view(text), px / 16.f, c[0], c[1], c[2], 1.f, align);
}
void VISE_CALL on_hud(void*, const vise_draw_api_v1* d) {
    if (!g.awake.load(std::memory_order_relaxed) && !g.panel_log) return;
    if (g.stopping || !g.ready || !d || d->viewport_height <= 0) return;
    const uint64_t now = now_ms();
    std::string text;
    bool closing, armed;
    {
        std::lock_guard<std::mutex> hold(g.lock);
        if (now < g.text_until) text = g.text;
        closing = g.machine.phase() == skipcp::Phase::Closing;
        armed = g.machine.armed(now);
    }
    if (text.empty() && !closing && !g.panel_log) return;
    const bool open = g.game.pause_open();
    if (g.panel_log) {  // once per pause in a mission, a moment after it opened, three times at most
        if (open && !g.was_open) g.opened = now;
        g.was_open = open;
        if (open && g.opened && now - g.opened > 1200 && g.game.mission_running()) {
            g.opened = 0;
            logf(VISE_LOG_INFO, "mission panel recorded: %d widgets", skipcp::write_panel(g.game, g.dir + L"SkipCheckpoint-panel.txt"));
            if (++g.dumps == 3) g.panel_log = false;
        }
    }
    // On some setups the script tick stands still while the game is paused. Then the menu is closed from here.
    if (closing && open && now - g.ticked > 400 && now - g.closed_by_hud > 1000) g.closed_by_hud = now, (void)g.game.close_pause();
    if (text.empty()) return;
    static constexpr float kPink[3] = {1.f, .56f, .78f}, kWhite[3] = {.95f, .95f, .97f};
    const float s = d->viewport_height / 1080.f, w = d->viewport_width;
    if (open) {  // under Quit Mission
        const float right = w - 55.f * s, y = 448.f * s;
        if (armed) draw_text(d, right, y, "Skip Checkpoint?", 26.f * s, VISE_TEXT_WEIGHT_SEMIBOLD, kPink, VISE_TEXT_ALIGN_RIGHT);
        draw_text(d, right, y + (armed ? 36.f * s : 0.f), text, 21.f * s, VISE_TEXT_WEIGHT_REGULAR, kWhite, VISE_TEXT_ALIGN_RIGHT);
    } else {
        const float bw = 640.f * s, y = 64.f * s;
        if (d->draw_rect) d->draw_rect(d->ctx, (w - bw) / 2, y, bw, 52.f * s, .08f, .08f, .11f, .82f, 0.f);
        draw_text(d, w / 2, y + 13.f * s, text, 22.f * s, VISE_TEXT_WEIGHT_SEMIBOLD, kWhite, VISE_TEXT_ALIGN_CENTER);
    }
}

void read_settings() {
    HMODULE self = nullptr;
    wchar_t path[1024]{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&g), &self);
    const DWORD n = GetModuleFileNameW(self, path, 1024);
    if (!n || n >= 1024) return;
    g.dir = path;
    g.dir.resize(g.dir.find_last_of(L"\\/") + 1);
    const std::wstring ini = g.dir + L"SkipCheckpoint.ini";
    g.confirm = GetPrivateProfileIntW(L"SkipCheckpoint", L"Confirm", 1, ini.c_str()) != 0;
    g.panel_log = GetPrivateProfileIntW(L"SkipCheckpoint", L"PanelLog", 0, ini.c_str()) != 0;
    wchar_t key[32]{};
    GetPrivateProfileStringW(L"SkipCheckpoint", L"Hotkey", L"", key, 32, ini.c_str());
    std::string name;
    for (const wchar_t* p = key; *p; p++) name += *p < 128 ? static_cast<char>(*p) : '?';
    g.hotkey = skipcp::key_code(name);
    if (!name.empty() && !g.hotkey) logf(VISE_LOG_WARN, "Hotkey \"%s\" is not a key this mod knows. Use F1 to F24, A to Z or 0 to 9", name.c_str());
}
void release() {
    if (vise_handle_valid(g.row)) (void)g.host.unregister_pause_entry(g.row);
    if (g.vh_row)
        if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
            if (const auto remove = reinterpret_cast<BOOL (*)(int)>(reinterpret_cast<void*>(GetProcAddress(vh, "pauseRowRemove")))) remove(g.vh_row);
    if (vise_handle_valid(g.key)) (void)g.host.unregister_key(g.key);
    if (vise_handle_valid(g.hud)) (void)g.host.unregister_hud(g.hud);
    if (vise_handle_valid(g.tick)) (void)g.host.unregister_tick(g.tick);
    g.row = g.key = g.hud = g.tick = {};
    g.vh_row = 0;
    if (g.once) CloseHandle(g.once);
    g.once = nullptr;
}
}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info) return VISE_ERR_INVALID_ARG;
    vise::fill_info(info, kLabel, SKIPCP_VERSION, "ywsav");
    info->abi_minor = kMinHostMinor;  // not the header's own version, so that older hosts take it too
    if (host->abi_major != VISE_ABI_MAJOR || host->abi_minor < kMinHostMinor) return VISE_ERR_ABI_MISMATCH;
    g.host = vise::Host(host);
    // With both loaders installed, or the file in two folders, only the first copy runs.
    char name[64];
    snprintf(name, sizeof(name), "Local\\SkipCheckpoint-%lu", static_cast<unsigned long>(GetCurrentProcessId()));
    g.once = CreateMutexA(nullptr, FALSE, name);
    if (g.once && GetLastError() == ERROR_ALREADY_EXISTS) {
        logf(VISE_LOG_WARN, "already loaded by another copy of the file: this one stays off");
        CloseHandle(g.once);
        g.once = nullptr;
        return VISE_ERR_ALREADY_REGISTERED;
    }
    g.stopping = false;
    read_settings();
    set_up();  // ViceHook wants its rows this early. What isn't there yet is added by the tick
    vise_status_t st = g.host.register_tick(on_tick, nullptr, &g.tick);
    if (st != VISE_OK) return release(), st;
    if (g.host.register_hud(on_hud, nullptr, &g.hud) != VISE_OK) logf(VISE_LOG_WARN, "no overlay: messages only go to the log");
    if (g.hotkey && g.host.register_key(on_key, nullptr, &g.key) != VISE_OK) logf(VISE_LOG_WARN, "the hotkey could not be registered");
    g.awake = true;
    logf(VISE_LOG_INFO, SKIPCP_VERSION " loaded (host ABI 1.%u)", host->abi_minor);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {
    g.stopping = true;
    release();
}
