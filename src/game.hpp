// Copyright (C) 2026 ywsav. All rights reserved.
#pragma once
// What the mod reads from GTA VI 1.0.2.1 (Xbox Series build). Every runner maps this same image, so the offsets hold on
// all of them. Reads go through ReadProcessMemory: a bad address gives "no" and never a crash.
//
// Layouts: VISE (MIT, letilav0) for the pause menu, the mission flag and closing the menu; the README lists the rest.
#include <windows.h>

#include <cstdint>
#include <cstring>

namespace skipcp {
constexpr uint32_t kBuildStamp = 0x6AF783D4;
constexpr uint64_t kBuildSize = 184995840;

class Game {
public:
    static bool peek(uint64_t at, void* out, size_t n) {
        SIZE_T got = 0;
        return at > 0x10000 && at < 0x7FFFFFFF0000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
    }
    template <class T> static T get(uint64_t at, T none = {}) {
        T v{};
        return peek(at, &v, sizeof(v)) ? v : none;
    }

    // False when the code isn't the one these offsets were made for.
    bool open(uint64_t image) {
        image_ = image;
        // SET_MISSION_FLAG's setter: cmp [rip+a], cl; je +6; mov [rip+b], cl; ret. Both must name the same byte.
        const uint64_t setter = image + 0x3E95DE0;
        uint8_t c[15]{};
        if (!peek(setter, c, sizeof(c)) || c[0] != 0x38 || c[1] != 0x0D || c[6] != 0x74 || c[7] != 0x06 || c[8] != 0x88 || c[9] != 0x0D || c[14] != 0xC3) return false;
        int32_t a, b;
        memcpy(&a, c + 2, 4);
        memcpy(&b, c + 10, 4);
        flag_ = setter + 6 + static_cast<int64_t>(a);
        if (flag_ != setter + 14 + static_cast<int64_t>(b)) return false;
        // UIAPPS::_CLOSE_ALL_UIAPPS: puts "close" in the UI's own queue, from any thread.
        static constexpr uint8_t kClose[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x35, 0x1C, 0xC4, 0x92, 0x05, 0x48, 0x85, 0xF6, 0x74, 0x07, 0x31, 0xC9, 0xE8};
        uint8_t have[sizeof(kClose)]{};
        close_ = peek(image + 0x44F8570, have, sizeof(have)) && !memcmp(have, kClose, sizeof(have)) ? image + 0x44F8570 : 0;
        return true;
    }

    [[nodiscard]] uint64_t image() const { return image_; }
    [[nodiscard]] bool mission_running() const { return get<uint8_t>(flag_) != 0; }

    // The part of the mission that was reported to the game last, 0: unknown.
    [[nodiscard]] uint32_t part() const {
        const uint64_t at = get<uint64_t>(image_ + 0x9E24D98);
        return at ? get<uint32_t>(at + 0x1AC) : 0;
    }
    [[nodiscard]] uint64_t pause_component() const {
        const uint64_t screens = get<uint64_t>(image_ + 0x0999ABD8), table = get<uint64_t>(screens + 0x20);
        const uint16_t n = get<uint16_t>(screens + 0x28);
        if (!screens || !table || n > 512) return 0;
        for (uint16_t i = 0; i < n; i++)
            if (get<uint32_t>(table + i * 16ull) == 0x01C46AD2) return get<uint64_t>(table + i * 16ull + 8);  // joaat("PauseMenu")
        return 0;
    }
    [[nodiscard]] bool pause_open() const {
        const uint64_t c = pause_component();
        const uint32_t shown = get<uint32_t>(c + 0x34);
        return c && get<uint8_t>(c + 0x3A) == 2 && get<uint16_t>(c + 0x38, 1) == 0 && ((shown & 2) || !(shown & 1));
    }
    bool close_pause() const { return close_ && reinterpret_cast<uint8_t (*)()>(close_)() != 0; }

#ifdef SKIPCP_TEST
    void set_close_for_test(uint64_t at) { close_ = at; }
#endif

private:
    uint64_t image_ = 0, flag_ = 0, close_ = 0;
};
}  // namespace skipcp
