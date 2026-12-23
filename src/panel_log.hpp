// Copyright (C) 2026 ywsav. All rights reserved.
#pragma once
// Development only (PanelLog=1): writes down how the open pause menu is built, to find the Retry / Restart / Quit list.
#include <cstdio>
#include <string>

#include "game.hpp"

namespace skipcp {
inline bool is_box(const Game& g, uint64_t vt) {
    for (uint64_t c : {0x061A1AC0ull, 0x0631AD00ull, 0x06310470ull, 0x063100A0ull, 0x061A0F90ull, 0x061A7660ull})
        if (vt == g.image() + c) return true;
    return false;
}
inline void write_widget(const Game& g, FILE* f, uint64_t node, int depth, int& left) {
    const uint64_t vt = Game::get<uint64_t>(node);
    if (depth > 32 || vt < g.image() || vt >= g.image() + kBuildSize || --left < 0) return;
    const bool box = is_box(g, vt);
    const uint32_t n = box ? Game::get<uint32_t>(node + 0x16C) : 0;
    fprintf(f, "%*s%llX vt %llX flags %08X %s %08X\n", depth * 2, "", static_cast<unsigned long long>(node), static_cast<unsigned long long>(vt - g.image()),
            Game::get<uint32_t>(node + 0x148), box ? "kids" : "label", box ? n : Game::get<uint32_t>(node + 0x198));
    const uint64_t kids = box ? Game::get<uint64_t>(node + 0x170) : 0;
    for (uint32_t i = 0; kids && n <= 512 && i < n; i++)
        if (const uint64_t k = Game::get<uint64_t>(kids + i * 8ull)) write_widget(g, f, k, depth + 1, left);
}
inline int write_panel(const Game& g, const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"a");
    if (!f) return 0;
    const uint64_t c = g.pause_component();
    int left = 4000;
    fprintf(f, "=== part %08X, component %llX\n", g.part(), static_cast<unsigned long long>(c));
    uint64_t last = 0;
    for (uint64_t o = 0; c && o < 0x400 && left > 0; o += 8) {
        const uint64_t q = Game::get<uint64_t>(c + o);
        if (!q || q == last || !is_box(g, Game::get<uint64_t>(q))) continue;
        last = q;
        fprintf(f, "--- root at +%llX\n", static_cast<unsigned long long>(o));
        write_widget(g, f, q, 0, left);
    }
    fclose(f);
    return 4000 - (left < 0 ? 0 : left);
}
}  // namespace skipcp
