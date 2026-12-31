// Parameter table and factory presets. Plain C++17.
#pragma once
#include "Engine.h"

namespace dust {
struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };
inline const std::array<Info, kNumParams>& params() {
    static const std::array<Info, kNumParams> p {{
        {"atmType", "Атмосфера", 0.0f, 4.0f, 0.0f, 1.0f, "Треск|Плазма|Дрон|Ветер|Винил"},
        {"atmTone", "Тон", 0.0f, 1.0f, 0.5f, 0.01f, nullptr},
        {"atmDens", "Плотность", 0.0f, 1.0f, 0.5f, 0.01f, nullptr},
        {"gate", "Пульс", 0.0f, 5.0f, 0.0f, 1.0f, "Без пульса|1/8|1/16|1/8 триоли|1/16 триоли|Сайдчейн"},
        {"gateDepth", "Глубина", 0.0f, 1.0f, 0.8f, 0.01f, nullptr},
        {"atmLevel", "Уровень", 0.0f, 1.0f, 0.7f, 0.01f, nullptr},
        {"riseLen", "Длина", 0.0f, 4.0f, 2.0f, 1.0f, "1 такт|2 такта|4 такта|8 тактов|16 тактов"},
        {"riseStart", "Start", 0.0f, 0.9f, 0.0f, 0.01f, nullptr},
        {"riseEnd", "End", 0.1f, 1.0f, 1.0f, 0.01f, nullptr},
        {"riseCut", "Drop Cut", 0.0f, 3.0f, 1.0f, 1.0f, "Без паузы|Пауза 1/16|Пауза 1/8|Пауза 1/4"},
        {"risePitch", "Подъём", 0.0f, 1.0f, 0.6f, 0.01f, nullptr},
        {"riseNoise", "Шум / Тон", 0.0f, 1.0f, 0.55f, 0.01f, nullptr},
        {"riseLevel", "Уровень", 0.0f, 1.0f, 0.75f, 0.01f, nullptr},
        {"hitDecay", "Затухание", 0.3f, 8.0f, 2.5f, 0.01f, nullptr},
        {"hitSub", "Суб", 0.0f, 1.0f, 0.85f, 0.01f, nullptr},
        {"hitBurst", "Разряд", 0.0f, 1.0f, 0.55f, 0.01f, nullptr},
        {"hitTail", "Хвост", 0.0f, 1.0f, 0.45f, 0.01f, nullptr},
        {"hitLevel", "Уровень", 0.0f, 1.0f, 0.8f, 0.01f, nullptr},
        {"fillPat", "Паттерн", 0.0f, 8.0f, 0.0f, 1.0f, "Ролл|Ускорение|Реверс|Томы|Триоли|Ломаный|Тарелка+ролл|Хэты|Заика"},
        {"fillLen", "Длина филла", 0.0f, 1.0f, 1.0f, 1.0f, "1/2 такта|1 такт"},
        {"fillTone", "Тон", 0.0f, 1.0f, 0.55f, 0.01f, nullptr},
        {"grime", "Паршивость", 0.0f, 1.0f, 0.15f, 0.01f, nullptr},
        {"fillLevel", "Уровень", 0.0f, 1.0f, 0.75f, 0.01f, nullptr},
        {"key", "Тональность", 0.0f, 11.0f, 0.0f, 1.0f, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B"},
        {"auto", "Авто-структура", 0.0f, 3.0f, 0.0f, 1.0f, "Авто выкл|Каждые 4 такта|Каждые 8 тактов|Каждые 16 тактов"},
        {"autoAtm", "Атмосфера", 0.0f, 1.0f, 0.0f, 1.0f, "Off|On"},
        {"autoRise", "Разгон", 0.0f, 1.0f, 1.0f, 1.0f, "Off|On"},
        {"autoHit", "Удар", 0.0f, 1.0f, 1.0f, 1.0f, "Off|On"},
        {"autoFill", "Филл", 0.0f, 1.0f, 1.0f, 1.0f, "Off|On"},
        {"space", "Пространство", 0.0f, 1.0f, 0.3f, 0.01f, nullptr},
        {"volume", "Громкость", 0.0f, 1.0f, 0.75f, 0.01f, nullptr}}};
    return p;
}
struct Preset { const char* category; const char* name; std::vector<std::pair<int, float>> set; };
inline const std::vector<Preset>& factory() {
    static const std::vector<Preset> list {
        {"Atmos", "Наэлектризованный воздух", {{AtmType, 0}, {AtmTone, 0.6f}, {AtmDensity, 0.55f}}},
        {"Atmos", "Плазменный трансформатор", {{AtmType, 1}, {AtmTone, 0.45f}, {AtmDensity, 0.4f}, {Key, 5}}},
        {"Atmos", "Дрон под бетоном", {{AtmType, 2}, {AtmTone, 0.3f}, {AtmDensity, 0.5f}, {Space, 0.5f}}},
        {"Atmos", "Ветер в вентиляции", {{AtmType, 3}, {AtmTone, 0.4f}, {AtmDensity, 0.6f}, {Space, 0.45f}}},
        {"Atmos", "Виниловый песок", {{AtmType, 4}, {AtmTone, 0.55f}, {AtmDensity, 0.35f}, {Space, 0.1f}}},
        {"Atmos", "Пульс 1-16", {{AtmType, 1}, {AtmTone, 0.7f}, {AtmDensity, 0.5f}, {Gate, 2}, {GateDepth, 0.9f}}},
        {"Atmos", "Триольный треск", {{AtmType, 0}, {AtmTone, 0.75f}, {AtmDensity, 0.85f}, {Gate, 3}, {GateDepth, 0.85f}}},
        {"Atmos", "Сайдчейн дрон", {{AtmType, 2}, {AtmTone, 0.55f}, {AtmDensity, 0.6f}, {Gate, 5}, {GateDepth, 1}, {Key, 9}}},
        {"Atmos", "Ветер качает", {{AtmType, 3}, {AtmTone, 0.55f}, {AtmDensity, 0.35f}, {Gate, 5}, {GateDepth, 0.8f}}},
        {"Atmos", "Ночная проводка", {{AtmType, 0}, {AtmTone, 0.25f}, {AtmDensity, 0.3f}, {Gate, 1}, {GateDepth, 0.5f}, {Space, 0.55f}}},
        {"Risers", "Классический разгон 8", {{RiseLen, 3}, {RiseNoise, 0.55f}, {RisePitch, 0.6f}, {RiseCut, 1}}},
        {"Risers", "Белый шум 4", {{RiseLen, 2}, {RiseNoise, 1}, {RisePitch, 0}, {RiseCut, 1}}},
        {"Risers", "Сирена 4", {{RiseLen, 2}, {RiseNoise, 0.1f}, {RisePitch, 1}, {RiseCut, 2}}},
        {"Risers", "Короткий подхват", {{RiseLen, 0}, {RiseNoise, 0.7f}, {RisePitch, 0.5f}, {RiseCut, 0}}},
        {"Risers", "Долгий подъём 16", {{RiseLen, 4}, {RiseNoise, 0.5f}, {RisePitch, 0.7f}, {RiseCut, 2}, {Space, 0.45f}}},
        {"Risers", "Резкий обрыв", {{RiseLen, 1}, {RiseNoise, 0.4f}, {RisePitch, 0.8f}, {RiseCut, 3}, {RiseStart, 0.2f}}},
        {"Risers", "Неполный разгон", {{RiseLen, 2}, {RiseNoise, 0.6f}, {RisePitch, 0.4f}, {RiseEnd, 0.7f}, {Space, 0.5f}}},
        {"Risers", "Горячий старт", {{RiseLen, 3}, {RiseNoise, 0.3f}, {RisePitch, 0.55f}, {RiseStart, 0.45f}, {RiseCut, 1}, {Key, 7}}},
        {"Impacts", "Бетонный удар", {{HitDecay, 2.5f}, {HitSub, 0.9f}, {HitBurst, 0.6f}, {HitTail, 0.4f}}},
        {"Impacts", "Суб-бомба", {{HitDecay, 4}, {HitSub, 1}, {HitBurst, 0.25f}, {HitTail, 0.15f}, {Space, 0.2f}}},
        {"Impacts", "Электрический разряд", {{HitDecay, 1.5f}, {HitSub, 0.5f}, {HitBurst, 1}, {HitTail, 0.5f}}},
        {"Impacts", "Металлический купол", {{HitDecay, 5}, {HitSub, 0.6f}, {HitBurst, 0.35f}, {HitTail, 1}, {Space, 0.6f}, {Key, 2}}},
        {"Impacts", "Короткий панч", {{HitDecay, 0.6f}, {HitSub, 0.95f}, {HitBurst, 0.55f}, {HitTail, 0.1f}, {Space, 0.08f}}},
        {"Impacts", "Кинотеатр", {{HitDecay, 7}, {HitSub, 0.85f}, {HitBurst, 0.7f}, {HitTail, 0.7f}, {Space, 0.75f}}},
        {"Impacts", "Стеклянный всплеск", {{HitDecay, 2}, {HitSub, 0.35f}, {HitBurst, 0.8f}, {HitTail, 0.85f}, {Key, 9}, {Space, 0.5f}}},
        {"Fills", "Снейр-ролл", {{FillPattern, 0}, {FillLen, 1}, {Grime, 0.05f}}},
        {"Fills", "Ускорение", {{FillPattern, 1}, {FillLen, 1}, {Grime, 0.1f}}},
        {"Fills", "Реверс-тарелка", {{FillPattern, 2}, {FillLen, 1}, {FillTone, 0.7f}, {Space, 0.4f}}},
        {"Fills", "Томы в тоннеле", {{FillPattern, 3}, {FillLen, 1}, {Space, 0.5f}, {FillTone, 0.4f}}},
        {"Fills", "Триоли", {{FillPattern, 4}, {FillLen, 0}, {Grime, 0.2f}}},
        {"Fills", "Ломаный бит", {{FillPattern, 5}, {FillLen, 1}, {Grime, 0.35f}}},
        {"Fills", "Тарелка и ролл", {{FillPattern, 6}, {FillLen, 1}, {FillTone, 0.65f}}},
        {"Fills", "Шторм хэтов", {{FillPattern, 7}, {FillLen, 0}, {FillTone, 0.8f}, {Grime, 0.15f}}},
        {"Fills", "Сломанный заика", {{FillPattern, 8}, {FillLen, 1}, {Grime, 0.85f}, {FillTone, 0.55f}}},
        {"Fills", "Паршивый ролл", {{FillPattern, 0}, {FillLen, 0}, {Grime, 1}, {FillTone, 0.45f}}},
        {"Kits", "Переход на 8 тактов", {{Auto, 2}, {AutoAtm, 0}, {AutoRise, 1}, {AutoHit, 1}, {AutoFill, 1}, {RiseLen, 1}, {FillPattern, 1}, {FillLen, 1}, {Volume, 0.7f}}},
        {"Kits", "Полный антураж", {{Auto, 3}, {AutoAtm, 1}, {AutoRise, 1}, {AutoHit, 1}, {AutoFill, 1}, {AtmType, 0}, {AtmLevel, 0.45f}, {RiseLen, 3}, {FillPattern, 6}, {FillLen, 1}, {Volume, 0.7f}}},
        {"Kits", "Дроп каждые 4", {{Auto, 1}, {AutoAtm, 0}, {AutoRise, 1}, {AutoHit, 1}, {AutoFill, 0}, {RiseLen, 0}, {RiseCut, 2}, {HitDecay, 1.5f}, {Volume, 0.7f}}},
        {"Kits", "Грязный лофт", {{Auto, 2}, {AutoAtm, 1}, {AutoRise, 0}, {AutoHit, 1}, {AutoFill, 1}, {AtmType, 4}, {AtmLevel, 0.6f}, {FillPattern, 8}, {Grime, 0.7f}, {FillLen, 1}, {Space, 0.45f}, {Volume, 0.7f}}}};
    return list;
}
inline Values valuesFor(const Preset& p) {
    Values v{}; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].def;
    for (auto& s : p.set) v[size_t(s.first)] = s.second;
    return v;
}
}
