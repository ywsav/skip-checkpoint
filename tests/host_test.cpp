// Runs the real plugin against a fake game and four fake loaders.
#include "../src/plugin.cpp"

#include <sys/mman.h>

#include <cassert>
#include <new>
#include <vector>

uint64_t fake_now;
int mutexes, ini_confirm, ini_panel;
const wchar_t* ini_key;
bool vicehook_loaded;

static uint8_t* image;
alignas(16) static uint8_t comp[0x600], table[0x20], screens[0x40], part[0x200], panel[0x200], label[0x200];
static uint64_t kids[1];
static uint8_t* flag;
static vise_tick_fn tick;
static vise_hud_fn hud;
static vise_key_fn key;
static vise_pause_select_fn sel;
static void (*vh_fn)(int, void*);
static int skips, closes, cutscene, draws, old_draws, natives, reject_top;
static bool in_tick, no_rows, late_image, close_works;
static uint32_t stamp;
static std::vector<std::string> said;

template <class T> static void put(void* p, size_t o, T v) { memcpy(static_cast<uint8_t*>(p) + o, &v, sizeof(v)); }
static uint8_t close_ui() { return closes++, put(comp, 0x3A, uint8_t{1}), 1; }
static int row_add(const char*, const char*, void (*f)(int, void*), void*) { return vh_fn = f, 5; }
static int row_remove(int) { return vh_fn = nullptr, 1; }
void* vicehook_export(const char* n) { return !strcmp(n, "pauseRowAdd") ? reinterpret_cast<void*>(row_add) : reinterpret_cast<void*>(row_remove); }

static vise_status_t invoke(void*, uint64_t h, vise_native_ctx_v1* c) {
    assert(in_tick);
    natives++;
    c->return_count = 1;
    c->returns[0] = h == 0x5729033625EDA6F2 ? cutscene : 0;
    if (h == kSubmitEvent) {
        const auto o = reinterpret_cast<uint64_t*>(c->args[0]), t = reinterpret_cast<uint64_t*>(c->args[1]), p = reinterpret_cast<uint64_t*>(c->args[2]);
        const auto r = reinterpret_cast<uint8_t*>(t[2]);
        uint32_t id;
        uint16_t size;
        memcpy(&id, r + 0x18, 4), memcpy(&size, r + 0x70, 2);
        assert(c->arg_count == 3 && o[0] == 4 && id == 0xD0BD8EBC && size == 4 && p[0] == 1);
        skips++;
    }
    return VISE_OK;
}
static vise_host_api_v1 host(int minor) {
    vise_host_api_v1 h{};
    h.size = sizeof(h), h.abi_major = 1, h.abi_minor = static_cast<uint16_t>(minor);
    h.log = [](void*, vise_log_level_t, vise_str_view_t m) { said.emplace_back(m.data, m.len); };
    h.register_tick = [](void*, vise_tick_fn f, void*, vise_handle_t* o) { return tick = f, o->id = 1, VISE_OK; };
    h.register_hud = [](void*, vise_hud_fn f, void*, vise_handle_t* o) { return hud = f, o->id = 2, VISE_OK; };
    h.register_key = [](void*, vise_key_fn f, void*, vise_handle_t* o) { return key = f, o->id = 4, VISE_OK; };
    h.register_pause_entry = [](void*, const vise_pause_entry_desc_v1* d, vise_handle_t* o) {
        assert(d->size == 48);
        if (no_rows) return VISE_ERR_NOT_SUPPORTED;
        if (d->flags && reject_top) return VISE_ERR_INVALID_ARG;
        return sel = d->on_select, o->id = 3, VISE_OK;
    };
    h.unregister_tick = [](void*, vise_handle_t) { return tick = nullptr, VISE_OK; };
    h.unregister_hud = [](void*, vise_handle_t) { return hud = nullptr, VISE_OK; };
    h.unregister_key = [](void*, vise_handle_t) { return key = nullptr, VISE_OK; };
    h.unregister_pause_entry = [](void*, vise_handle_t) { return sel = nullptr, VISE_OK; };
    h.invoke_native = invoke;
    h.target_image = [](void*, vise_target_image_info_v1* i) {
        if (late_image) return VISE_ERR_UNAVAILABLE;
        return i->coff_timestamp = stamp, i->image_size = skipcp::kBuildSize, i->base_address = reinterpret_cast<uint64_t>(image), VISE_OK;
    };
    return h;
}
static void frames(uint64_t ms, bool ticks = true, bool old_draw = false) {
    vise_draw_api_v1 d{};
    d.size = old_draw ? offsetof(vise_draw_api_v1, draw_text_px) : sizeof(d);
    d.viewport_width = 3840, d.viewport_height = 2160;
    d.draw_rect = [](void*, float, float, float, float, float, float, float, float, float) {};
    d.draw_text = [](void*, float, float, vise_str_view_t, float, float, float, float, float, int32_t) { old_draws++; };
    d.draw_text_px = [](void*, float, float, vise_str_view_t, float, int32_t, float, float, float, float, int32_t) { draws++; };
    for (const uint64_t end = fake_now + ms; fake_now < end; fake_now += 16) {
        if (ticks && tick) in_tick = true, tick(nullptr, .016), in_tick = false;
        if (hud) hud(nullptr, &d);
    }
}
static bool heard(const char* s) {
    for (const auto& m : said)
        if (m.find(s) != std::string::npos) return true;
    return false;
}
static void fresh() {
    g.~State(), new (&g) State();
    fake_now = 1000, mutexes = 0, ini_confirm = 1, ini_panel = 0, ini_key = L"", vicehook_loaded = no_rows = late_image = false, stamp = skipcp::kBuildStamp;
    skips = closes = cutscene = draws = old_draws = natives = reject_top = 0;
    sel = nullptr, vh_fn = nullptr, key = nullptr, said.clear();
    put(comp, 0x3A, uint8_t{1}), put(part, 0x1AC, 0x11u), *flag = 0;
}
static void open_menu() { put(comp, 0x3A, uint8_t{2}); }
static void close_menu() { put(comp, 0x3A, uint8_t{1}); }

int main() {
    image = static_cast<uint8_t*>(mmap(nullptr, skipcp::kBuildSize, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    put(image, 0x0999ABD8, reinterpret_cast<uint64_t>(screens)), put(screens, 0x20, reinterpret_cast<uint64_t>(table)), put(screens, 0x28, uint16_t{1});
    put(table, 0, 0x01C46AD2u), put(table, 8, reinterpret_cast<uint64_t>(comp)), put(image, 0x9E24D98, reinterpret_cast<uint64_t>(part));
    put(comp, 0x80, reinterpret_cast<uint64_t>(panel)), put(panel, 0, reinterpret_cast<uint64_t>(image) + 0x0631AD00), put(panel, 0x16C, 1u), put(panel, 0x170, reinterpret_cast<uint64_t>(kids));
    kids[0] = reinterpret_cast<uint64_t>(label), put(label, 0, reinterpret_cast<uint64_t>(image) + 0x1000);
    flag = image + 0x9000000;
    uint8_t* s = image + 0x3E95DE0;
    s[0] = 0x38, s[1] = 0x0D, s[6] = 0x74, s[7] = 0x06, s[8] = 0x88, s[9] = 0x0D, s[14] = 0xC3;
    put(s, 2, static_cast<int32_t>(flag - (s + 6))), put(s, 10, static_cast<int32_t>(flag - (s + 14)));
    vise_plugin_info_v1 info{};

    {   // the current VISE: two picks, one skip, and asleep before and after
        fresh();
        ini_panel = 1;
        auto h = host(10);
        assert(vise_plugin_init(&h, &info) == VISE_OK && info.abi_minor == 5 && sel);
        sel(nullptr, {}), frames(300);
        assert(heard("only works during a mission") && !skips);
        frames(9000), *flag = 1, open_menu(), frames(2000);
        assert(heard("mission panel recorded: 2 widgets"));
        natives = 0;
        assert(!g.awake);
        sel(nullptr, {}), frames(300), assert(!closes);
        g.game.set_close_for_test(reinterpret_cast<uint64_t>(close_ui));
        sel(nullptr, {}), frames(2000);
        assert(closes == 1 && skips == 1 && draws > 0);
        put(part, 0x1AC, 0x22u), frames(300), assert(heard("Checkpoint skipped"));
        frames(6000), assert(!g.awake && skips == 1);
        const int n = natives, dr = draws;
        frames(60000), assert(natives == n && draws == dr);  // a minute of play costs nothing
        frames(6000), cutscene = 1, open_menu(), sel(nullptr, {}), sel(nullptr, {}), frames(20000);
        assert(skips == 1 && heard("during a cutscene"));
        vise_plugin_shutdown(&h);
        assert(!tick && !hud && !sel && !mutexes);
    }
    {   // an old VISE: no main-list flag, no sized text, the game mapped late, ticks that stop while paused
        fresh();
        reject_top = 1, late_image = true;
        auto h = host(5);
        assert(vise_plugin_init(&h, &info) == VISE_OK && !sel);
        frames(500), late_image = false, frames(1500);
        assert(sel);
        g.game.set_close_for_test(reinterpret_cast<uint64_t>(close_ui));
        *flag = 1, open_menu(), sel(nullptr, {}), frames(100, false, true), sel(nullptr, {}), frames(1500, false, true);
        assert(closes == 1 && !skips && old_draws && !draws);
        frames(1500, true, true), assert(skips == 1);
        vise_plugin_shutdown(&h);
    }
    {   // ViceHook: its own pause row; the player closes the menu when the game's close isn't found
        fresh();
        no_rows = vicehook_loaded = true;
        auto h = host(8);
        assert(vise_plugin_init(&h, &info) == VISE_OK && vh_fn);
        *flag = 1, open_menu(), vh_fn(5, nullptr), frames(4000), vh_fn(5, nullptr), frames(2000);
        assert(heard("Close the pause menu to skip") && !skips);
        close_menu(), frames(1500), assert(skips == 1);
        vise_plugin_shutdown(&h);
        assert(!vh_fn);
    }
    {   // no pause rows at all: the hotkey works, also with Confirm=0
        fresh();
        no_rows = true, ini_key = L"F6", ini_confirm = 0;
        auto h = host(8);
        assert(vise_plugin_init(&h, &info) == VISE_OK && key);
        frames(12000), assert(heard("no pause menu button"));
        *flag = 1, key(nullptr, 0x76, 1, 0), key(nullptr, 0x75, 0, 0), key(nullptr, 0x75, 1, VISE_KEY_MOD_REPEAT), frames(2000), assert(!skips);
        key(nullptr, 0x75, 1, 0), frames(2000), assert(skips == 1);
        // a second copy of the file stays off
        vise_plugin_info_v1 other{};
        const State* before = &g;
        assert(before == &g && vise_plugin_init(&h, &other) == VISE_ERR_ALREADY_REGISTERED);
        vise_plugin_shutdown(&h);
    }
    {   // another game build, other code at the same stamp, a loader that is too old
        fresh();
        stamp = 1;
        auto h = host(10);
        assert(vise_plugin_init(&h, &info) == VISE_OK && !sel), frames(3000), assert(!sel && !g.awake && heard("stays off"));
        vise_plugin_shutdown(&h);
        fresh(), s[0] = 0;
        assert(vise_plugin_init(&h, &info) == VISE_OK && !sel), vise_plugin_shutdown(&h), s[0] = 0x38;
        fresh();
        auto old = host(4);
        assert(vise_plugin_init(&old, &info) == VISE_ERR_ABI_MISMATCH);
    }
    printf("host: all passed\n");
}
