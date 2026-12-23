#include "../src/logic.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace skipcp;
static bool has(const char* m, const char* s) { return m && strstr(m, s); }
int main() {
    World play{true, false, false, 7}, paused{true, true, false, 7};
    { Machine m; assert(has(m.select(1000, false), "only works")); assert(!m.armed(1000)); assert(has(m.select(1100, true), "again")); }
    { Machine m; m.select(1000, true); assert(has(m.select(1000 + Machine::kConfirmMs + 1, true), "again")); assert(m.phase() == Phase::Idle); }  // confirm expired
    { // full run: exactly one submit, only after pause is closed and calm
        Machine m; m.select(1000, true); m.select(2000, true); assert(m.phase() == Phase::Closing);
        assert(m.step(2010, paused).close_pause); assert(!m.step(2100, paused).close_pause); assert(m.step(3100, paused).close_pause);
        int submits = 0; uint64_t at = 0;
        for (uint64_t t = 3200; t < 9000; t += 16) { auto a = m.step(t, play); if (a.submit_skip) submits++, at = t; }
        assert(submits == 1 && at >= 3900); assert(has(m.select(9000, true), "Wait"));
        World next = play; next.part = 9; assert(has(m.step(9100, next).message, "skipped")); assert(m.phase() == Phase::Idle);
        assert(has(m.select(9200, true), "Wait")); assert(has(m.select(at + 10001, true), "again")); }
    { // busy delays, then cancels without a submit
        Machine m; m.select(1000, true); m.select(1100, true); World b = play; b.busy = true;
        const char* last = nullptr; for (uint64_t t = 1200; t < 20000; t += 50) { auto a = m.step(t, b); assert(!a.submit_skip); if (a.message) last = a.message; }
        assert(has(last, "cutscene")); }
    { // short busy: goes on afterwards
        Machine m; m.select(1000, true); m.select(1100, true); World b = play; b.busy = true; int s = 0;
        for (uint64_t t = 1200; t < 6000; t += 50) s += m.step(t, t < 4000 ? b : play).submit_skip;
        assert(s == 1); }
    { Machine m; m.select(1000, true); m.select(1100, true); World n = play; n.mission = false; m.step(1200, n); assert(has(m.step(1300, n).message, "no mission")); }
    { Machine m; m.select(1000, true); m.select(1100, true); m.step(1200, play); assert(has(m.step(1300, paused).message, "opened again")); }
    { Machine m; m.select(1000, true); m.select(1100, true); const char* l = nullptr; int s = 0;
      for (uint64_t t = 1200; t < 60000; t += 50) { auto a = m.step(t, play); s += a.submit_skip; if (a.message) l = a.message; } assert(s == 1 && has(l, "didn't skip")); }
    { Machine m; m.select(1000, true); m.select(1100, true); const char* l = nullptr;
      for (uint64_t t = 1200; t < 70000; t += 50) { auto a = m.step(t, paused); assert(!a.submit_skip); if (a.message) l = a.message; } assert(has(l, "stayed open")); }
    { Machine m; m.select(1000, true, false); assert(m.phase() == Phase::Closing); }  // Confirm=0
    { Machine m; m.select(1000, true); assert(m.armed(1001)); m.select(1100, false); assert(!m.armed(1101)); }  // left the mission: not armed any more
    assert(key_code("F6") == 0x75 && key_code("f24") == 0x87 && key_code("k") == 'K' && key_code("7") == '7');
    assert(!key_code("") && !key_code("F0") && !key_code("F25") && key_code("F") == 0x46 && !key_code("Insert") && !key_code("?"));
    puts("logic: all passed");
}
