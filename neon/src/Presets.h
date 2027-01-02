// NeonMix parameters and factory presets.
#pragma once
#include "Engine.h"

namespace neon {
struct Info { std::string id, name; float lo, hi, def, step; const char* choices; };

inline const std::vector<Info>& params() {
    static const std::vector<Info> list = [] {
        std::vector<Info> p = {
            {"genre", "Жанр", 0, 12, 0, 1, "Нейтральный|Pop|Rock|Trap|EDM|Phonk|Brazilian Phonk|Hyperpop|Jersey Club|Pluggnb|Digicore|Breakcore|Эталон"},
            {"platform", "Площадка", 0, 3, 0, 1, "Spotify -14|Apple Music -16|SoundCloud / Клуб -8|Overdrive -5"},
            {"amount", "AI Amount", 0, 100, 75, 1, nullptr}, {"tone", "Tone", -100, 100, 0, 1, nullptr}, {"space", "Space", 0, 100, 50, 1, nullptr},
            {"punch", "Punch", 0, 100, 25, 1, nullptr}, {"warmth", "Warmth", 0, 100, 20, 1, nullptr}, {"louder", "Loudness dB", -4, 4, 0, 0.1f, nullptr},
            {"sections", "Авто по секциям", 0, 1, 1, 1, "Off|On"},
        };
        static const char* hz[kBands] = {"45 Гц", "90 Гц", "180 Гц", "360 Гц", "720 Гц", "1.8 кГц", "4.5 кГц", "11 кГц"};
        for (int i = 0; i < kBands; ++i) p.push_back({"eq" + std::to_string(i), std::string("EQ ") + hz[i], -8, 8, 0, 0.1f, nullptr});
        static const char* band[3] = {"Низ", "Середина", "Верх"};
        for (int b = 0; b < 3; ++b) {
            const std::string n = band[b], id = "c" + std::to_string(b);
            p.push_back({id + "t", n + ": порог", -12, 12, 0, 0.1f, nullptr}); p.push_back({id + "r", n + ": ratio x", 0, 3, 1, 0.05f, nullptr});
            p.push_back({id + "a", n + ": атака x", 0.25f, 4, 1, 0.05f, nullptr}); p.push_back({id + "l", n + ": релиз x", 0.25f, 4, 1, 0.05f, nullptr});
            p.push_back({id + "g", n + ": уровень", -9, 9, 0, 0.1f, nullptr});
        }
        p.push_back({"plow", "Атака низа", -50, 100, 0, 1, nullptr}); p.push_back({"pmid", "Атака середины", -50, 100, 0, 1, nullptr});
        p.push_back({"mono", "Моно ниже, Гц", 20, 250, 120, 1, nullptr}); p.push_back({"air", "Воздух по бокам", -6, 6, 1, 0.1f, nullptr});
        p.push_back({"ceiling", "Потолок dB", -3, -0.1f, -1, 0.1f, nullptr});
        return p;
    }();
    return list;
}
inline Values defaults() { Values v {}; for (int i = 0; i < kParams; ++i) v[size_t(i)] = params()[size_t(i)].def; return v; }

struct Preset { const char* category; const char* name; std::vector<std::pair<int, float>> set; };
inline const std::vector<Preset>& factory() {
    static const std::vector<Preset> list = [] {
        std::vector<Preset> out;
        struct Row { const char* cat; const char* name; int genre, platform, amount, tone, space, punch, warmth; float louder, mono; };
        static const Row rows[] = {
            {"Стриминг", "Чистый стриминг", 0, 0, 70, 0, 50, 20, 10, 0, 120},   {"Стриминг", "Apple Music мягко", 0, 1, 60, 0, 50, 15, 15, 0, 120},
            {"Стриминг", "Поп на Spotify", 1, 0, 75, 8, 58, 30, 15, 0, 120},    {"Стриминг", "Рок живьём", 2, 0, 65, 0, 55, 35, 35, 0, 90},
            {"Клуб и SoundCloud", "Поп погромче", 1, 2, 80, 10, 60, 35, 20, 0, 120},   {"Клуб и SoundCloud", "Trap с жирным низом", 3, 2, 85, -5, 55, 45, 25, 0, 130},
            {"Клуб и SoundCloud", "EDM на фестиваль", 4, 2, 80, 5, 65, 45, 20, 0, 130}, {"Клуб и SoundCloud", "Jersey-кач", 8, 2, 80, 5, 58, 60, 25, 0, 120},
            {"Клуб и SoundCloud", "Pluggnb облако", 9, 2, 65, -10, 72, 10, 30, -1, 110}, {"Клуб и SoundCloud", "Digicore ярко", 10, 2, 80, 20, 62, 30, 25, 0, 120},
            {"Underground", "Phonk из кассеты", 5, 2, 85, -20, 40, 40, 70, 0, 140},    {"Underground", "Phonk на убой", 5, 3, 90, -10, 45, 55, 80, 0, 140},
            {"Underground", "Brazilian Phonk", 6, 3, 90, 5, 38, 65, 75, 0, 150},       {"Underground", "Hyperpop стекло", 7, 2, 85, 30, 70, 35, 30, 0, 120},
            {"Underground", "Hyperpop перегруз", 7, 3, 90, 25, 65, 45, 65, 0, 120},    {"Underground", "Breakcore в лоб", 11, 3, 80, 10, 60, 70, 45, 0, 110},
            {"Характер", "Только громкость", 0, 2, 0, 0, 50, 0, 0, 0, 20},             {"Характер", "Тёплый и тёмный", 0, 0, 65, -30, 48, 20, 60, 0, 120},
            {"Характер", "Яркий и широкий", 1, 0, 70, 30, 75, 25, 15, 0, 130},         {"Характер", "Ударный", 0, 2, 75, 0, 52, 90, 20, 0, 120},
            {"Эталон", "По эталону на стриминг", 12, 0, 85, 0, 50, 20, 10, 0, 120},      {"Эталон", "По эталону на клуб", 12, 2, 85, 0, 50, 30, 20, 0, 120},
        };
        for (const auto& r : rows)
            out.push_back({r.cat, r.name, {{GenreP, float(r.genre)}, {Platform, float(r.platform)}, {Amount, float(r.amount)}, {Tone, float(r.tone)}, {Space, float(r.space)},
                                           {Punch, float(r.punch)}, {Warmth, float(r.warmth)}, {Louder, r.louder}, {MonoHz, r.mono}}});
        return out;
    }();
    return list;
}
}
