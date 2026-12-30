# DubBass
Дабстеп-бас синт (VST3, Windows) для FL Studio.

## Установка
1. Вкладка Actions → последний запуск "Build Windows VST3" → Artifacts → скачать `DubBass-Windows-VST3`.
2. Распаковать папку `DubBass.vst3` в `C:\Program Files\Common Files\VST3\`.
3. FL Studio: Options → Manage plugins → Find installed plugins, затем добавить DubBass в Channel rack.

## Управление
Ноты в piano roll: каждая новая берёт другой звук. GRIT — грязь, SPEED — скорость качания,
VARIETY — сколько звуков чередуется, SUB, VOLUME, SHUFFLE — новый вариант.
Ноты C1–E1 (зажатые) фиксируют звук: wobble, growl, reese, screech, metal. Играть бас удобно в октаве C3.

Использует [JUCE](https://juce.com) (AGPLv3 / лицензия JUCE).
