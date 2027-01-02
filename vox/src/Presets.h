// CRT Vocal Rack parameters and factory presets.
#pragma once
#include "Engine.h"

namespace vrack {
struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };

inline const std::vector<Info>& params() {
    static const std::vector<Info> list = {
        {"aggro", "Шёпот <> Агрессия", -100, 100, 0, 1, nullptr}, {"energy", "Спокойствие <> Энергия", -100, 100, 0, 1, nullptr},
        {"punch", "Тягучесть <> Атака", -100, 100, 0, 1, nullptr}, {"out", "Выход dB", -18, 12, 0, 0.1f, nullptr},
        {"mudhz", "Частота коробки", 150, 300, 220, 1, nullptr}, {"esshz", "Частота свиста", 5000, 9000, 6500, 10, nullptr},
        // pedals: on, mix, four knobs
        {"cl_on", "Clean", 0, 1, 1, 1, "Off|On"}, {"cl_mix", "Mix", 0, 100, 100, 1, nullptr},
        {"cl_gate", "Гейт dB", -80, -20, -55, 0.5f, nullptr}, {"cl_cut", "Low Cut", 40, 200, 85, 1, nullptr}, {"cl_mud", "Коробка", 0, 100, 40, 1, nullptr}, {"cl_ess", "De-Ess", 0, 100, 45, 1, nullptr},
        {"co_on", "Comp", 0, 1, 1, 1, "Off|On"}, {"co_mix", "Mix", 0, 100, 100, 1, nullptr},
        {"co_thr", "Порог", -50, 0, -20, 0.5f, nullptr}, {"co_rat", "Ratio", 1, 10, 3, 0.1f, nullptr}, {"co_att", "Атака", 1, 80, 10, 0.5f, nullptr}, {"co_rel", "Релиз", 20, 500, 120, 1, nullptr},
        {"tu_on", "Tune", 0, 1, 1, 1, "Off|On"}, {"tu_mix", "Mix", 0, 100, 100, 1, nullptr},
        {"tu_key", "Тональность", 0, 11, 0, 1, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B"}, {"tu_scale", "Лад", 0, 2, 0, 1, "Хромат.|Мажор|Минор"}, {"tu_speed", "Скорость", 0, 100, 55, 1, nullptr}, {"tu_shift", "Сдвиг", -12, 12, 0, 1, nullptr},
        {"sa_on", "Tone", 0, 1, 1, 1, "Off|On"}, {"sa_mix", "Mix", 0, 100, 100, 1, nullptr},
        {"sa_type", "Характер", 0, 4, 0, 1, "Лампа|Кассета|Мегафон|Телефон|Перегруз"}, {"sa_drive", "Драйв", 0, 100, 25, 1, nullptr}, {"sa_tone", "Тон", 0, 100, 55, 1, nullptr}, {"sa_air", "Воздух", 0, 100, 30, 1, nullptr},
        {"db_on", "Double", 0, 1, 1, 1, "Off|On"}, {"db_mix", "Mix", 0, 100, 35, 1, nullptr},
        {"db_width", "Ширина", 0, 100, 65, 1, nullptr}, {"db_det", "Расстройка", 0, 100, 35, 1, nullptr}, {"db_low", "Октава -", 0, 100, 0, 1, nullptr}, {"db_high", "Октава +", 0, 100, 0, 1, nullptr},
        {"sp_on", "Space", 0, 1, 1, 1, "Off|On"}, {"sp_mix", "Mix", 0, 100, 60, 1, nullptr},
        {"sp_rev", "Ревер", 0, 100, 35, 1, nullptr}, {"sp_del", "Эхо", 0, 100, 25, 1, nullptr}, {"sp_time", "Доля эха", 0, 4, 1, 1, "1/4|1/8|1/8 с точкой|1/16|1/2"}, {"sp_duck", "Дакинг", 0, 100, 70, 1, nullptr},
    };
    return list;
}
inline Values defaults() { Values v {}; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].def; return v; }

struct Preset { const char* category; const char* name; std::vector<std::pair<int, float>> set; const char* order; };

inline const std::vector<Preset>& factory() {
    static const std::vector<Preset> list = [] {
        std::vector<Preset> out;
        struct Row {
            const char* cat; const char* name; int aggro, energy, punch;
            float ratio, speed;                // speed < 0: tune off
            int type, drive, tone, air;        // character
            int dbl, low, high;                // double mix, octaves
            int rev, del, time, space;         // space mix 0 = off
            const char* order = "012345";
        };
        static const Row rows[] = {
            {"Чистый голос", "Студийная чистка", 0, 0, 0, 3, -1, 1, 10, 52, 30, 0, 0, 0, 25, 0, 1, 40},
            {"Чистый голос", "Подкаст крупным планом", -10, -30, 0, 3.5f, -1, 0, 15, 50, 20, 0, 0, 0, 20, 0, 1, 0},
            {"Чистый голос", "Прозрачный и воздушный", -35, 0, 0, 2.5f, 35, 1, 8, 58, 65, 20, 0, 0, 35, 15, 1, 45},
            {"Чистый голос", "Тёплая лампа", 5, -15, 0, 3, 30, 0, 35, 45, 20, 0, 0, 0, 28, 10, 1, 40},
            {"Чистый голос", "Шёпот на ухо", -90, -50, -10, 4, 30, 1, 10, 52, 55, 30, 0, 0, 30, 10, 0, 35},
            {"Чистый голос", "Кассетная гитарная песня", -20, -40, 0, 3, -1, 1, 38, 42, 15, 0, 0, 0, 40, 12, 0, 45},
            {"Рэп и Речитатив", "Плотный рэп", 20, 10, 40, 4.5f, 40, 0, 30, 55, 30, 20, 0, 0, 12, 20, 1, 35},
            {"Рэп и Речитатив", "Трэп мелодик", 15, 25, 15, 4, 92, 1, 25, 60, 45, 35, 0, 0, 30, 35, 2, 60},
            {"Рэп и Речитатив", "Фонк из подвала", 70, 10, 30, 6, -1, 4, 45, 35, 0, 25, 35, 0, 22, 20, 1, 40},
            {"Рэп и Речитатив", "Дрилл вплотную", 40, 5, 70, 5, 50, 0, 35, 58, 25, 20, 15, 0, 10, 15, 3, 35},
            {"Рэп и Речитатив", "Агрессивный кач", 90, 45, 50, 6, -1, 4, 38, 60, 20, 40, 10, 0, 15, 18, 1, 35},
            {"Рэп и Речитатив", "Ленивый флоу", -15, -35, -55, 3.5f, 65, 1, 28, 42, 20, 30, 0, 0, 35, 40, 2, 55},
            {"Поп и Мелодик", "Радио-поп", 10, 20, 10, 3.5f, 60, 1, 18, 62, 55, 35, 0, 0, 35, 22, 1, 55},
            {"Поп и Мелодик", "Широкий припев", 10, 75, 10, 3.5f, 55, 0, 22, 58, 45, 65, 0, 12, 40, 30, 0, 65},
            {"Поп и Мелодик", "Интимная баллада", -55, -55, -20, 3, 35, 0, 15, 50, 40, 15, 0, 0, 55, 18, 0, 55},
            {"Поп и Мелодик", "R&B шёлк", -25, -10, -10, 3, 70, 1, 22, 50, 40, 30, 10, 0, 40, 28, 2, 55},
            {"Поп и Мелодик", "Инди с плёнки", 0, -10, 0, 3, 25, 1, 50, 40, 15, 45, 0, 0, 38, 30, 1, 55},
            {"Поп и Мелодик", "Гиперпоп", 35, 65, 20, 5, 100, 4, 18, 72, 70, 40, 0, 45, 30, 35, 3, 55},
            {"Автотюн", "Жёсткий эффект", 5, 15, 10, 4, 100, 1, 18, 62, 45, 25, 0, 0, 28, 25, 1, 50},
            {"Автотюн", "Мягкая подтяжка", 0, 0, 0, 3, 28, 0, 12, 54, 35, 15, 0, 0, 25, 10, 1, 45},
            {"Автотюн", "Робот", 25, 10, 20, 6, 100, 3, 35, 60, 20, 30, 0, 25, 15, 30, 3, 45, "012345"},
            {"Автотюн", "Тюн после перегруза", 40, 20, 10, 4, 95, 4, 30, 55, 30, 30, 0, 0, 25, 30, 2, 50, "013245"},
            {"Атмосфера", "Собор в паузах", -30, -30, -20, 3, 40, 1, 12, 55, 50, 25, 0, 0, 85, 20, 0, 75},
            {"Атмосфера", "Эхо на полдоли", -10, 15, -10, 3, 55, 1, 20, 55, 40, 25, 0, 0, 30, 75, 2, 70},
            {"Атмосфера", "Призрак октавой выше", -60, -10, -70, 3, 70, 1, 15, 60, 60, 60, 0, 55, 75, 45, 0, 75},
            {"Атмосфера", "Провалившийся вокал", -20, -45, -100, 4, 60, 1, 40, 38, 10, 50, 30, 0, 65, 45, 4, 70},
            {"Атмосфера", "Хор из одного голоса", -10, 40, -20, 3, 75, 1, 15, 55, 45, 85, 35, 30, 55, 20, 0, 65},
            {"Атмосфера", "Демон снизу", 50, -10, -20, 5, 80, 4, 35, 40, 0, 45, 90, 0, 45, 25, 1, 55},
            {"Эффекты", "Мегафон", 45, 20, 20, 6, -1, 2, 65, 55, 0, 0, 0, 0, 18, 20, 1, 35},
            {"Эффекты", "Старый телефон", 0, -10, 0, 5, -1, 3, 40, 50, 0, 0, 0, 0, 15, 0, 1, 30},
            {"Эффекты", "Рация", 60, 0, 40, 8, -1, 3, 85, 65, 0, 0, 0, 0, 0, 12, 3, 30},
            {"Эффекты", "Перегруженная кассета", 30, -10, 0, 4, -1, 1, 85, 40, 10, 30, 0, 0, 30, 20, 1, 45},
            {"Эффекты", "Телефон в соборе", -10, -20, -20, 4, 40, 3, 30, 55, 0, 0, 0, 0, 80, 40, 2, 70},
            {"Эффекты", "Эхо в мегафон", 40, 30, 10, 4, -1, 2, 50, 55, 0, 25, 0, 0, 30, 60, 1, 65, "012453"},
        };
        for (const auto& r : rows) {
            Preset p {r.cat, r.name, {}, r.order};
            auto set = [&](int i, float v) { p.set.push_back({i, v}); };
            set(Aggro, float(r.aggro)); set(Energy, float(r.energy)); set(Punch, float(r.punch));
            set(param(Comp, B), r.ratio);
            set(param(Tune, On), r.speed >= 0 ? 1.0f : 0.0f); if (r.speed >= 0) set(param(Tune, C), r.speed);
            set(param(Sat, A), float(r.type)); set(param(Sat, B), float(r.drive)); set(param(Sat, C), float(r.tone)); set(param(Sat, D), float(r.air));
            if (r.type == 2 || r.type == 3) set(param(Clean, D), 25);
            set(param(Double, On), r.dbl > 0 || r.low > 0 || r.high > 0 ? 1.0f : 0.0f); set(param(Double, Mix), float(std::max(r.dbl, (r.low + r.high) / 2)));
            set(param(Double, C), float(r.low)); set(param(Double, D), float(r.high));
            set(param(Space, On), r.space > 0 ? 1.0f : 0.0f); set(param(Space, Mix), float(r.space)); set(param(Space, A), float(r.rev)); set(param(Space, B), float(r.del)); set(param(Space, C), float(r.time));
            out.push_back(std::move(p));
        }
        return out;
    }();
    return list;
}
}
