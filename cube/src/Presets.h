// Parameter table and factory presets. Plain C++17.
#pragma once
#include "Gen.h"
#include <utility>

namespace cube {
enum Param { Inst, Style, Key, Mode, Part, Bars, Density, Complexity, Swing, Humanize, Glide, Seed, Sound, Reverb, Volume, Preview, MidiOut, kNumParams };
struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };
inline const std::array<Info, kNumParams>& params() {
    static const std::array<Info, kNumParams> p {{
        {"inst", "Инструмент", 0, 8, 2, 1, "Синт|Бас|Лид|Хай-хэт|Пианино|Аккорды|Гитара|Духовые|Пэд"},
        {"style", "Жанр", 0, 7, 0, 1, "Фонк|Трэп|Гиперпоп|Эмбиент / Космо|R&B 2000-х|EDM / Транс|Драм-н-бэйс|Брейкбит"},
        {"key", "Тоника", 0, 11, 0, 1, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B"},
        {"mode", "Лад", 0, 6, 1, 1, "Мажор|Минор|Гарм. минор|Дорийский|Фригийский|Минорная пентатоника|Мажорная пентатоника"},
        {"part", "Роль партии", 0, 5, 0, 1, "Лид-мелодия|Сложный ритм / Роллы|Доп. мелодия|Аккорды|Космо-аккорды|Арпеджио"},
        {"bars", "Тактов", 0, 3, 2, 1, "1|2|4|8"},
        {"density", "Плотность", 0, 1, .5f, .01f, nullptr},
        {"complexity", "Сложность", 0, 1, .5f, .01f, nullptr},
        {"swing", "Свинг", 0, 1, 0, .01f, nullptr},
        {"humanize", "Живость", 0, 1, .2f, .01f, nullptr},
        {"glide", "Глайды", 0, 1, 1, 1, "Off|On"},
        {"seed", "Вариант", 0, 9999, 1, 1, nullptr},
        {"sound", "Тембр", 0, 5, 3, 1, "Cosmic Pad|Electric Piano|Pluck|Analog Lead|Sub Bass|Crisp Hi-Hat"},
        {"reverb", "Реверб", 0, 1, .25f, .01f, nullptr},
        {"volume", "Громкость", 0, 1, .7f, .01f, nullptr},
        {"preview", "Превью-звук", 0, 1, 1, 1, "Off|On"},
        {"midiOut", "MIDI Out", 0, 1, 1, 1, "Off|On"}}};
    return p;
}
using Values = std::array<float, kNumParams>;
inline Settings settingsFor(const Values& v) {
    auto i = [&](int k) { return int(v[size_t(k)] + 0.5f); };
    Settings s;
    s.instrument = i(Inst); s.genre = i(Style); s.key = i(Key); s.scale = i(Mode); s.role = i(Part); s.bars = 1 << i(Bars);
    s.density = v[Density]; s.complexity = v[Complexity]; s.swing = v[Swing]; s.humanize = v[Humanize]; s.glide = i(Glide) != 0; s.seed = uint32_t(i(Seed));
    return s;
}
struct Preset { const char* category; const char* name; std::vector<std::pair<int, float>> set; };
inline const std::vector<Preset>& factory() {
    static const std::vector<Preset> list {
        {"Phonk & Trap", "Мемфис колокольчик", {{Inst, 2}, {Style, 0}, {Part, 0}, {Key, 1}, {Mode, 4}, {Bars, 2}, {Density, 0.55f}, {Complexity, 0.4f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.25f}, {Seed, 424}}},
        {"Phonk & Trap", "Дрифт 808", {{Inst, 1}, {Style, 0}, {Part, 0}, {Key, 5}, {Mode, 4}, {Bars, 2}, {Density, 0.5f}, {Complexity, 0.45f}, {Swing, 0.0f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 5732}}},
        {"Phonk & Trap", "Ночной дрифт лид", {{Inst, 0}, {Style, 0}, {Part, 0}, {Key, 4}, {Mode, 2}, {Bars, 2}, {Density, 0.65f}, {Complexity, 0.6f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.2f}, {Seed, 2668}}},
        {"Phonk & Trap", "Фонк стэбы", {{Inst, 5}, {Style, 0}, {Part, 3}, {Key, 0}, {Mode, 1}, {Bars, 2}, {Density, 0.5f}, {Complexity, 0.3f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.2f}, {Seed, 8976}}},
        {"Phonk & Trap", "Трэп роллы", {{Inst, 3}, {Style, 1}, {Part, 1}, {Key, 0}, {Mode, 1}, {Bars, 2}, {Density, 0.65f}, {Complexity, 0.7f}, {Swing, 0.0f}, {Sound, 5}, {Reverb, 0.05f}, {Seed, 3020}}},
        {"Phonk & Trap", "Трэп 808 скольжение", {{Inst, 1}, {Style, 1}, {Part, 0}, {Key, 7}, {Mode, 1}, {Bars, 2}, {Density, 0.4f}, {Complexity, 0.5f}, {Swing, 0.0f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 2054}}},
        {"Phonk & Trap", "Тёмный трэп белл", {{Inst, 4}, {Style, 1}, {Part, 0}, {Key, 9}, {Mode, 2}, {Bars, 2}, {Density, 0.4f}, {Complexity, 0.35f}, {Swing, 0.0f}, {Sound, 1}, {Reverb, 0.45f}, {Seed, 6204}}},
        {"Phonk & Trap", "Трэп контрмелодия", {{Inst, 2}, {Style, 1}, {Part, 2}, {Key, 9}, {Mode, 2}, {Bars, 2}, {Density, 0.45f}, {Complexity, 0.4f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.35f}, {Seed, 186}}},
        {"Hyperpop & EDM", "Гиперпоп карамель", {{Inst, 2}, {Style, 2}, {Part, 0}, {Key, 2}, {Mode, 0}, {Bars, 2}, {Density, 0.75f}, {Complexity, 0.65f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.2f}, {Seed, 6899}}},
        {"Hyperpop & EDM", "Гиперпоп арп", {{Inst, 0}, {Style, 2}, {Part, 5}, {Key, 6}, {Mode, 0}, {Bars, 2}, {Density, 0.78f}, {Complexity, 0.8f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.2f}, {Seed, 5955}}},
        {"Hyperpop & EDM", "Сверхзвуковые роллы", {{Inst, 2}, {Style, 2}, {Part, 1}, {Key, 4}, {Mode, 6}, {Bars, 1}, {Density, 0.7f}, {Complexity, 0.9f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.15f}, {Seed, 946}}},
        {"Hyperpop & EDM", "Транс арпеджио", {{Inst, 0}, {Style, 5}, {Part, 5}, {Key, 9}, {Mode, 1}, {Bars, 3}, {Density, 0.6f}, {Complexity, 0.55f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.4f}, {Seed, 5100}}},
        {"Hyperpop & EDM", "Фестивальный лид", {{Inst, 2}, {Style, 5}, {Part, 0}, {Key, 5}, {Mode, 1}, {Bars, 3}, {Density, 0.55f}, {Complexity, 0.35f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.3f}, {Seed, 9203}}},
        {"Hyperpop & EDM", "Офбит аккорды", {{Inst, 5}, {Style, 5}, {Part, 3}, {Key, 7}, {Mode, 1}, {Bars, 2}, {Density, 0.55f}, {Complexity, 0.3f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.25f}, {Seed, 1446}}},
        {"Hyperpop & EDM", "Качающий бас", {{Inst, 1}, {Style, 5}, {Part, 0}, {Key, 9}, {Mode, 1}, {Bars, 1}, {Density, 0.7f}, {Complexity, 0.3f}, {Swing, 0.0f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 3654}}},
        {"Hyperpop & EDM", "EDM хэты", {{Inst, 3}, {Style, 5}, {Part, 0}, {Key, 0}, {Mode, 1}, {Bars, 0}, {Density, 0.45f}, {Complexity, 0.2f}, {Swing, 0.0f}, {Sound, 5}, {Reverb, 0.05f}, {Seed, 5566}}},
        {"Cosmic", "Туманность", {{Inst, 8}, {Style, 3}, {Part, 4}, {Key, 0}, {Mode, 3}, {Bars, 3}, {Density, 0.4f}, {Complexity, 0.4f}, {Swing, 0.0f}, {Sound, 0}, {Reverb, 0.65f}, {Seed, 6499}}},
        {"Cosmic", "Космо-аккорды", {{Inst, 5}, {Style, 3}, {Part, 4}, {Key, 4}, {Mode, 1}, {Bars, 2}, {Density, 0.6f}, {Complexity, 0.6f}, {Swing, 0.0f}, {Sound, 0}, {Reverb, 0.6f}, {Seed, 1128}}},
        {"Cosmic", "Орбита арп", {{Inst, 0}, {Style, 3}, {Part, 5}, {Key, 2}, {Mode, 3}, {Bars, 2}, {Density, 0.35f}, {Complexity, 0.7f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.7f}, {Seed, 1861}}},
        {"Cosmic", "Далёкий сигнал", {{Inst, 2}, {Style, 3}, {Part, 0}, {Key, 11}, {Mode, 5}, {Bars, 3}, {Density, 0.3f}, {Complexity, 0.5f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.65f}, {Seed, 9036}}},
        {"Cosmic", "Невесомый бас", {{Inst, 1}, {Style, 3}, {Part, 0}, {Key, 0}, {Mode, 1}, {Bars, 2}, {Density, 0.2f}, {Complexity, 0.3f}, {Swing, 0.0f}, {Sound, 4}, {Reverb, 0.15f}, {Seed, 5240}}},
        {"Cosmic", "Звёздный пиано", {{Inst, 4}, {Style, 3}, {Part, 5}, {Key, 5}, {Mode, 6}, {Bars, 2}, {Density, 0.3f}, {Complexity, 0.5f}, {Swing, 0.0f}, {Sound, 1}, {Reverb, 0.6f}, {Seed, 4410}}},
        {"Cosmic", "Духовой горизонт", {{Inst, 7}, {Style, 3}, {Part, 3}, {Key, 2}, {Mode, 1}, {Bars, 3}, {Density, 0.2f}, {Complexity, 0.3f}, {Swing, 0.0f}, {Sound, 3}, {Reverb, 0.55f}, {Seed, 3619}}},
        {"Cosmic", "Пыль комет", {{Inst, 8}, {Style, 3}, {Part, 5}, {Key, 7}, {Mode, 3}, {Bars, 2}, {Density, 0.5f}, {Complexity, 0.8f}, {Swing, 0.0f}, {Sound, 0}, {Reverb, 0.7f}, {Seed, 4271}}},
        {"R&B", "Аккорды 2000-х", {{Inst, 4}, {Style, 4}, {Part, 3}, {Key, 3}, {Mode, 0}, {Bars, 2}, {Density, 0.5f}, {Complexity, 0.7f}, {Swing, 0.45f}, {Sound, 1}, {Reverb, 0.3f}, {Seed, 8449}}},
        {"R&B", "Шёлковый пиано", {{Inst, 4}, {Style, 4}, {Part, 0}, {Key, 8}, {Mode, 0}, {Bars, 2}, {Density, 0.45f}, {Complexity, 0.55f}, {Swing, 0.4f}, {Sound, 1}, {Reverb, 0.35f}, {Seed, 3467}}},
        {"R&B", "Гитарный перебор", {{Inst, 6}, {Style, 4}, {Part, 5}, {Key, 4}, {Mode, 1}, {Bars, 2}, {Density, 0.4f}, {Complexity, 0.4f}, {Swing, 0.3f}, {Sound, 2}, {Reverb, 0.3f}, {Seed, 8620}}},
        {"R&B", "Гитарные аккорды", {{Inst, 6}, {Style, 4}, {Part, 3}, {Key, 9}, {Mode, 3}, {Bars, 2}, {Density, 0.55f}, {Complexity, 0.5f}, {Swing, 0.35f}, {Sound, 2}, {Reverb, 0.25f}, {Seed, 9794}}},
        {"R&B", "Бас с грувом", {{Inst, 1}, {Style, 4}, {Part, 0}, {Key, 1}, {Mode, 1}, {Bars, 2}, {Density, 0.55f}, {Complexity, 0.6f}, {Swing, 0.45f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 3367}}},
        {"R&B", "Вокальная линия", {{Inst, 0}, {Style, 4}, {Part, 0}, {Key, 6}, {Mode, 1}, {Bars, 2}, {Density, 0.4f}, {Complexity, 0.45f}, {Swing, 0.3f}, {Sound, 3}, {Reverb, 0.35f}, {Seed, 4920}}},
        {"R&B", "Свинг хэты", {{Inst, 3}, {Style, 4}, {Part, 0}, {Key, 0}, {Mode, 1}, {Bars, 1}, {Density, 0.6f}, {Complexity, 0.35f}, {Swing, 0.7f}, {Sound, 5}, {Reverb, 0.1f}, {Seed, 2543}}},
        {"R&B", "Медовые духовые", {{Inst, 7}, {Style, 4}, {Part, 2}, {Key, 10}, {Mode, 0}, {Bars, 2}, {Density, 0.45f}, {Complexity, 0.4f}, {Swing, 0.3f}, {Sound, 3}, {Reverb, 0.3f}, {Seed, 4351}}},
        {"Breaks & DnB", "Ликвид аккорды", {{Inst, 5}, {Style, 6}, {Part, 3}, {Key, 5}, {Mode, 1}, {Bars, 3}, {Density, 0.45f}, {Complexity, 0.6f}, {Swing, 0.0f}, {Sound, 1}, {Reverb, 0.45f}, {Seed, 1436}}},
        {"Breaks & DnB", "Нейро бас", {{Inst, 1}, {Style, 6}, {Part, 0}, {Key, 4}, {Mode, 4}, {Bars, 2}, {Density, 0.7f}, {Complexity, 0.75f}, {Swing, 0.0f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 3284}}},
        {"Breaks & DnB", "DnB арп", {{Inst, 0}, {Style, 6}, {Part, 5}, {Key, 9}, {Mode, 1}, {Bars, 2}, {Density, 0.75f}, {Complexity, 0.6f}, {Swing, 0.0f}, {Sound, 2}, {Reverb, 0.3f}, {Seed, 1849}}},
        {"Breaks & DnB", "Амен хэты", {{Inst, 3}, {Style, 6}, {Part, 1}, {Key, 0}, {Mode, 1}, {Bars, 2}, {Density, 0.8f}, {Complexity, 0.6f}, {Swing, 0.0f}, {Sound, 5}, {Reverb, 0.05f}, {Seed, 8592}}},
        {"Breaks & DnB", "Брейк рифф", {{Inst, 6}, {Style, 7}, {Part, 0}, {Key, 4}, {Mode, 5}, {Bars, 1}, {Density, 0.6f}, {Complexity, 0.6f}, {Swing, 0.3f}, {Sound, 2}, {Reverb, 0.2f}, {Seed, 8758}}},
        {"Breaks & DnB", "Брейк бас", {{Inst, 1}, {Style, 7}, {Part, 0}, {Key, 2}, {Mode, 3}, {Bars, 2}, {Density, 0.55f}, {Complexity, 0.55f}, {Swing, 0.25f}, {Sound, 4}, {Reverb, 0.05f}, {Seed, 4927}}},
        {"Breaks & DnB", "Брейк хэты", {{Inst, 3}, {Style, 7}, {Part, 0}, {Key, 0}, {Mode, 1}, {Bars, 1}, {Density, 0.5f}, {Complexity, 0.5f}, {Swing, 0.4f}, {Sound, 5}, {Reverb, 0.1f}, {Seed, 2802}}},
        {"Breaks & DnB", "Брасс панч", {{Inst, 7}, {Style, 7}, {Part, 3}, {Key, 7}, {Mode, 1}, {Bars, 1}, {Density, 0.55f}, {Complexity, 0.4f}, {Swing, 0.2f}, {Sound, 3}, {Reverb, 0.2f}, {Seed, 3961}}}};
    return list;
}
inline Values valuesFor(const Preset& p) {
    Values v{}; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].def;
    for (auto& s : p.set) v[size_t(s.first)] = s.second;
    return v;
}
}
