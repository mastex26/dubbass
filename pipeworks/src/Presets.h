// Parameter table and factory presets. Plain C++17.
#pragma once
#include "Engine.h"
#include <vector>

namespace pw {
struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };
inline const std::array<Info, kNumParams>& params() {
    static const std::array<Info, kNumParams> p {{
        {"subWave", "Саб волна", 0.0f, 1.0f, 0.0f, 1.0f, "Синус|Треугольник"},
        {"subLevel", "Саб", 0.0f, 1.0f, 0.8f, 0.01f, nullptr},
        {"warmth", "Теплота саба", 0.0f, 1.0f, 0.25f, 0.01f, nullptr},
        {"split", "Sub Split Гц", 100.0f, 120.0f, 110.0f, 1.0f, nullptr},
        {"reese", "Риз", 0.0f, 1.0f, 0.6f, 0.01f, nullptr},
        {"detune", "Турбина", 0.0f, 1.0f, 0.4f, 0.01f, nullptr},
        {"drift", "Дрейф", 0.0f, 1.0f, 0.3f, 0.01f, nullptr},
        {"pipes", "Трубы", 0.0f, 1.0f, 0.35f, 0.01f, nullptr},
        {"material", "Материал", 0.0f, 2.0f, 0.0f, 1.0f, "Чугун|Бетон|Жесть"},
        {"pipeMode", "Режим труб", 0.0f, 1.0f, 0.0f, 1.0f, "Труба в ноту|Комнатная труба"},
        {"pipeSize", "Размер", 0.0f, 1.0f, 0.4f, 0.01f, nullptr},
        {"pipeRing", "Звон", 0.0f, 1.0f, 0.4f, 0.01f, nullptr},
        {"noise", "Завод", 0.0f, 1.0f, 0.12f, 0.01f, nullptr},
        {"noiseType", "Шум", 0.0f, 2.0f, 0.0f, 1.0f, "Скрежет|Гул цеха|Пар"},
        {"punch", "Молот", 0.0f, 1.0f, 0.4f, 0.01f, nullptr},
        {"cutoff", "Срез", 0.0f, 1.0f, 0.55f, 0.01f, nullptr},
        {"reso", "Резонанс", 0.0f, 1.0f, 0.25f, 0.01f, nullptr},
        {"notch", "Notch", 0.0f, 1.0f, 0.0f, 0.01f, nullptr},
        {"formant", "Рычание", 0.0f, 1.0f, 0.0f, 0.01f, nullptr},
        {"vowel", "Гласная", 0.0f, 1.0f, 0.2f, 0.01f, nullptr},
        {"filterPos", "Фильтры", 0.0f, 1.0f, 0.0f, 1.0f, "До перегруза|После перегруза"},
        {"character", "Перегруз", 0.0f, 3.0f, 0.0f, 1.0f, "Ржавчина|Сварка|Металлолом|Фонк"},
        {"pressure", "Давление", 0.0f, 1.0f, 0.35f, 0.01f, nullptr},
        {"lfo1Rate", "LFO 1 темп", 0.0f, 7.0f, 2.0f, 1.0f, "1/1|1/2|1/4|1/8|1/8T|1/16|1/32|В герцах"},
        {"lfo1Hz", "Гц", 0.05f, 20.0f, 1.0f, 0.01f, nullptr},
        {"lfo1Depth", "Вибрация", 0.0f, 1.0f, 0.0f, 0.01f, nullptr},
        {"lfo1Target", "LFO 1 цель", 0.0f, 3.0f, 0.0f, 1.0f, "Фильтр|Труба|Расстройка|Notch"},
        {"lfo2Rate", "LFO 2 темп", 0.0f, 7.0f, 3.0f, 1.0f, "1/1|1/2|1/4|1/8|1/8T|1/16|1/32|В герцах"},
        {"lfo2Hz", "Гц", 0.05f, 20.0f, 0.3f, 0.01f, nullptr},
        {"lfo2Depth", "Пульсация", 0.0f, 1.0f, 0.0f, 0.01f, nullptr},
        {"lfo2Target", "LFO 2 цель", 0.0f, 3.0f, 3.0f, 1.0f, "Фильтр|Труба|Расстройка|Notch"},
        {"loft", "Бетонный лофт", 0.0f, 1.0f, 0.2f, 0.01f, nullptr},
        {"style", "Характер", 0.0f, 1.0f, 1.0f, 1.0f, "Удар 808|Гул Reese"},
        {"decay", "Decay 808", 0.0f, 1.0f, 0.5f, 0.01f, nullptr},
        {"release", "Release", 0.0f, 1.0f, 0.15f, 0.01f, nullptr},
        {"legato", "Режим", 0.0f, 1.0f, 1.0f, 1.0f, "Mono|Legato"},
        {"glide", "Glide", 0.0f, 1.0f, 0.15f, 0.01f, nullptr},
        {"velSens", "Velocity", 0.0f, 1.0f, 1.0f, 1.0f, "Off|On"},
        {"volume", "Громкость", 0.0f, 1.0f, 0.7f, 0.01f, nullptr}}};
    return p;
}
struct Preset { const char* category; const char* name; std::vector<std::pair<int, float>> set; };
inline const std::vector<Preset>& factory() {
    static const std::vector<Preset> list {
        {"808 Phonk", "Кувалда 808", {{Style, 0}, {Punch, 0.75f}, {Reese, 0.1f}, {Pipes, 0.1f}, {Character, 3}, {Pressure, 0.45f}, {Decay, 0.6f}, {Glide, 0.3f}, {Warmth, 0.4f}, {Noise, 0}, {Volume, 0.56f}}},
        {"808 Phonk", "Мемфис труба", {{Style, 0}, {Punch, 0.6f}, {Reese, 0.25f}, {Pipes, 0.4f}, {Character, 3}, {Pressure, 0.7f}, {Decay, 0.55f}, {Glide, 0.35f}, {Material, 2}, {Volume, 0.52f}}},
        {"808 Phonk", "Дрифт бас", {{Style, 0}, {Punch, 0.5f}, {Reese, 0.35f}, {Character, 3}, {Pressure, 0.85f}, {Decay, 0.7f}, {Cutoff, 0.65f}, {Glide, 0.4f}, {Noise, 0}, {Volume, 0.65f}}},
        {"808 Phonk", "Чистый 808", {{Style, 0}, {Punch, 0.45f}, {Reese, 0}, {Pipes, 0}, {Noise, 0}, {Warmth, 0.15f}, {Character, 0}, {Pressure, 0.12f}, {Decay, 0.65f}, {Loft, 0}, {Volume, 0.62f}}},
        {"808 Phonk", "Ржавый 808", {{Style, 0}, {Punch, 0.55f}, {Reese, 0.15f}, {Character, 0}, {Pressure, 0.65f}, {Decay, 0.55f}, {Warmth, 0.5f}, {Pipes, 0.2f}, {Volume, 0.56f}}},
        {"808 Phonk", "Сварочный пинок", {{Style, 0}, {Punch, 0.9f}, {Character, 1}, {Pressure, 0.6f}, {Decay, 0.25f}, {Cutoff, 0.6f}, {Reese, 0.3f}, {Volume, 0.56f}}},
        {"808 Phonk", "Короткий удар", {{Style, 0}, {Punch, 0.85f}, {Decay, 0.12f}, {Reese, 0.1f}, {Character, 3}, {Pressure, 0.4f}, {Release, 0.05f}, {Volume, 0.62f}}},
        {"808 Phonk", "Длинный хвост", {{Style, 0}, {Punch, 0.4f}, {Decay, 0.95f}, {Release, 0.35f}, {Character, 3}, {Pressure, 0.3f}, {Glide, 0.45f}, {Loft, 0.3f}, {Volume, 0.55f}}},
        {"Industrial Reese", "Классический риз", {{Reese, 0.8f}, {Detune, 0.55f}, {Pipes, 0.2f}, {Character, 0}, {Pressure, 0.4f}, {Cutoff, 0.5f}, {Volume, 0.54f}}},
        {"Industrial Reese", "Нейро насос", {{Reese, 0.85f}, {Detune, 0.5f}, {Notch, 0.9f}, {Lfo2Depth, 0.8f}, {Lfo2Rate, 3}, {Character, 1}, {Pressure, 0.5f}, {FilterPos, 1}, {Volume, 0.53f}}},
        {"Industrial Reese", "Рычащий цех", {{Reese, 0.8f}, {Formant, 0.8f}, {Vowel, 0.15f}, {Lfo1Depth, 0.6f}, {Lfo1Rate, 3}, {Character, 0}, {Pressure, 0.6f}, {Cutoff, 0.65f}, {Volume, 0.58f}}},
        {"Industrial Reese", "Вобл 1-8", {{Reese, 0.75f}, {Cutoff, 0.35f}, {Reso, 0.55f}, {Lfo1Depth, 0.85f}, {Lfo1Rate, 3}, {Character, 1}, {Pressure, 0.45f}, {Volume, 0.52f}}},
        {"Industrial Reese", "Триольный вентиль", {{Reese, 0.7f}, {Cutoff, 0.4f}, {Reso, 0.5f}, {Lfo1Depth, 0.8f}, {Lfo1Rate, 4}, {Character, 3}, {Pressure, 0.5f}, {Volume, 0.54f}}},
        {"Industrial Reese", "Металлический оскал", {{Reese, 0.7f}, {Character, 2}, {Pressure, 0.55f}, {Pipes, 0.35f}, {Material, 2}, {Cutoff, 0.7f}, {Volume, 0.52f}}},
        {"Industrial Reese", "Йой-бас", {{Formant, 1}, {Vowel, 0.4f}, {Lfo1Depth, 0.9f}, {Lfo1Rate, 2}, {Reese, 0.85f}, {Pressure, 0.5f}, {Character, 1}, {Volume, 0.54f}}},
        {"Industrial Reese", "Турбина", {{Reese, 0.9f}, {Detune, 0.9f}, {Drift, 0.8f}, {Character, 0}, {Pressure, 0.5f}, {Notch, 0.4f}, {Lfo2Depth, 0.5f}, {Lfo2Rate, 1}, {Volume, 0.54f}}},
        {"Factory Drones", "Заброшенный цех", {{Noise, 0.55f}, {NoiseType, 1}, {Pipes, 0.6f}, {PipeMode, 1}, {PipeSize, 0.7f}, {Material, 1}, {Loft, 0.6f}, {Release, 0.6f}, {Cutoff, 0.4f}, {Punch, 0}, {Volume, 0.54f}}},
        {"Factory Drones", "Паропровод", {{Noise, 0.6f}, {NoiseType, 2}, {Pipes, 0.5f}, {Material, 0}, {Pressure, 0.4f}, {Release, 0.55f}, {Punch, 0}, {Loft, 0.45f}, {Volume, 0.56f}}},
        {"Factory Drones", "Гул под полом", {{Reese, 0.35f}, {Pipes, 0.55f}, {PipeMode, 1}, {PipeSize, 0.9f}, {Material, 1}, {Cutoff, 0.3f}, {Lfo1Depth, 0.3f}, {Lfo1Rate, 0}, {Punch, 0}, {Release, 0.7f}, {Volume, 0.60f}}},
        {"Factory Drones", "Котельная", {{Noise, 0.45f}, {NoiseType, 0}, {Pipes, 0.65f}, {Material, 0}, {PipeMode, 1}, {PipeSize, 0.5f}, {PipeRing, 0.8f}, {Loft, 0.5f}, {Release, 0.5f}, {Punch, 0}, {Volume, 0.56f}}},
        {"Factory Drones", "Дышащая труба", {{Pipes, 0.7f}, {Lfo1Depth, 0.5f}, {Lfo1Rate, 0}, {Lfo1Target, 1}, {Reese, 0.4f}, {Release, 0.6f}, {Punch, 0}, {Material, 2}, {Volume, 0.59f}}},
        {"Factory Drones", "Ночная смена", {{Reese, 0.5f}, {Detune, 0.3f}, {Noise, 0.3f}, {NoiseType, 1}, {Lfo2Depth, 0.4f}, {Lfo2Rate, 0}, {Notch, 0.6f}, {Release, 0.65f}, {Cutoff, 0.35f}, {Punch, 0}, {Volume, 0.55f}}},
        {"Factory Drones", "Сигнал тревоги", {{Reese, 0.6f}, {Lfo1Depth, 0.9f}, {Lfo1Rate, 1}, {Lfo1Target, 1}, {Pipes, 0.6f}, {Material, 2}, {Pressure, 0.5f}, {Punch, 0}, {Release, 0.4f}, {Volume, 0.55f}}},
        {"Factory Drones", "Вентшахта", {{Noise, 0.7f}, {NoiseType, 2}, {Pipes, 0.8f}, {PipeMode, 1}, {PipeSize, 0.3f}, {Material, 2}, {Reese, 0.2f}, {SubLevel, 0.5f}, {Loft, 0.7f}, {Release, 0.6f}, {Punch, 0}, {Volume, 0.69f}}},
        {"Metal Plucks", "Удар по рельсу", {{Style, 0}, {Decay, 0.2f}, {Pipes, 0.9f}, {Material, 2}, {PipeRing, 0.8f}, {Punch, 0.8f}, {Reese, 0.3f}, {Character, 0}, {Pressure, 0.3f}, {SubLevel, 0.4f}, {Volume, 0.59f}}},
        {"Metal Plucks", "Чугунный щипок", {{Style, 0}, {Decay, 0.18f}, {Pipes, 0.8f}, {Material, 0}, {Punch, 0.6f}, {Cutoff, 0.6f}, {Reese, 0.5f}, {Volume, 0.57f}}},
        {"Metal Plucks", "Бетонный стук", {{Style, 0}, {Decay, 0.1f}, {Pipes, 0.7f}, {Material, 1}, {Punch, 1}, {Noise, 0.3f}, {Loft, 0.45f}, {Volume, 0.45f}}},
        {"Metal Plucks", "Труба в ноту", {{Style, 0}, {Decay, 0.35f}, {Pipes, 1}, {Material, 0}, {PipeRing, 0.7f}, {Reese, 0.1f}, {Noise, 0.25f}, {NoiseType, 2}, {SubLevel, 0.5f}, {Volume, 0.69f}}},
        {"Metal Plucks", "Жестяной степ", {{Style, 0}, {Decay, 0.14f}, {Pipes, 0.85f}, {Material, 2}, {PipeSize, 0.8f}, {Character, 1}, {Pressure, 0.35f}, {Punch, 0.4f}, {Volume, 0.63f}}},
        {"Metal Plucks", "Кислотный вентиль", {{Style, 0}, {Decay, 0.25f}, {Reese, 0.7f}, {Cutoff, 0.35f}, {Reso, 0.8f}, {Character, 1}, {Pressure, 0.5f}, {Punch, 0.3f}, {Glide, 0.3f}, {Volume, 0.54f}}},
        {"Metal Plucks", "Гаечный ключ", {{Style, 0}, {Decay, 0.22f}, {Pipes, 0.75f}, {Material, 2}, {Character, 2}, {Pressure, 0.4f}, {Punch, 0.7f}, {Volume, 0.58f}}},
        {"Metal Plucks", "Глухая заглушка", {{Style, 0}, {Decay, 0.16f}, {Pipes, 0.5f}, {Material, 1}, {Cutoff, 0.3f}, {Punch, 0.7f}, {Reese, 0.6f}, {Volume, 0.64f}}},
        {"Sub Monsters", "Чистый саб", {{Reese, 0}, {Pipes, 0}, {Noise, 0}, {Punch, 0.1f}, {Warmth, 0}, {Pressure, 0}, {Loft, 0}, {Volume, 0.64f}}},
        {"Sub Monsters", "Тёплый саб", {{Reese, 0}, {Pipes, 0}, {Noise, 0}, {Punch, 0.2f}, {Warmth, 0.65f}, {Pressure, 0.1f}, {Volume, 0.67f}}},
        {"Sub Monsters", "Саб для телефона", {{Warmth, 1}, {Reese, 0.15f}, {Pipes, 0}, {Noise, 0}, {Pressure, 0.25f}, {Cutoff, 0.35f}, {Volume, 0.67f}}},
        {"Sub Monsters", "Треугольный монстр", {{SubWave, 1}, {Warmth, 0.4f}, {Reese, 0.25f}, {Cutoff, 0.3f}, {Pressure, 0.3f}, {Noise, 0}, {Volume, 0.68f}}},
        {"Sub Monsters", "Саб с молотом", {{Style, 0}, {Punch, 0.8f}, {Warmth, 0.35f}, {Reese, 0}, {Pipes, 0}, {Noise, 0}, {Decay, 0.5f}, {Volume, 0.58f}}},
        {"Sub Monsters", "Скользящий саб", {{Glide, 0.55f}, {Warmth, 0.3f}, {Reese, 0.1f}, {Pipes, 0}, {Noise, 0}, {Punch, 0.15f}, {Volume, 0.64f}}},
        {"Sub Monsters", "Бетонная плита", {{Warmth, 0.5f}, {Pipes, 0.3f}, {Material, 1}, {Reese, 0.2f}, {Pressure, 0.2f}, {Loft, 0.25f}, {Punch, 0.5f}, {Volume, 0.64f}}},
        {"Sub Monsters", "Давление 100", {{Warmth, 0.8f}, {Reese, 0.4f}, {Pressure, 1}, {Character, 0}, {Cutoff, 0.4f}, {Noise, 0.05f}, {Volume, 0.58f}}}};
    return list;
}
inline Values valuesFor(const Preset& p) {
    Values v{}; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].def;
    for (auto& s : p.set) v[size_t(s.first)] = s.second;
    return v;
}
}
