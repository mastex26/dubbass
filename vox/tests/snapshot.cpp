// CI check: presets on disk and readable names, audio, voice scan, cassettes, state round trip, UI cost, pictures.
#include "../src/Plugin.cpp"
#include <cstdio>
static bool shoot(juce::Component& c, const char* name) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds());
    auto out = juce::File::getCurrentWorkingDirectory().getChildFile(name);
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream);
}
static void sing(juce::AudioBuffer<float>& b, int& t) {
    static double ph = 0;
    for (int i = 0; i < b.getNumSamples(); ++i, ++t) {
        const double s = t / 44100.0, beat = std::fmod(s, 0.9);
        const double midi = 57 + (int(s / 0.9) % 4) * 2 + 0.35 * std::sin(6.2831853 * 5 * s);
        ph += 440 * std::pow(2.0, (midi - 69) / 12) / 44100; ph -= std::floor(ph);
        float y = 0; for (int h = 1; h <= 10; ++h) y += float(std::sin(6.2831853 * h * ph) / h);
        y *= beat < 0.65 ? float(0.13 * std::min(1.0, beat * 30)) : 0.001f;
        b.setSample(0, i, y); b.setSample(1, i, y);
    }
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    VoxProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-vox-test");
    dir.deleteRecursively(); proc.setRoot(dir);
    proc.ensureFactory();
    const auto list = proc.scan();
    if (list.size() != vrack::factory().size()) return 2;
    for (auto& e : list) { if (!proc.load(e)) return 3; if (e.category.containsChar(juce::juce_wchar(0xd0))) return 4; }
    for (auto& e : list) if (e.name == msx::u8("Трэп мелодик")) proc.load(e);
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; int t = 0; float peak = 0;
    proc.startScan();
    const auto started = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 600; ++i) { sing(audio, t); proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); }
    const double seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000, audioSeconds = 600 * 512 / 44100.0;
    std::printf("audio cost: %.1f%% of one core\n", 100 * seconds / audioSeconds);
    if (peak < 0.05f || peak > 0.97f) return 5;
    proc.finishScan(); std::printf("%s\n", proc.scanText.toRawUTF8());
    if (!proc.scanText.startsWith(msx::u8("Готово"))) return 6;
    proc.record(0); proc.movePedal(3, 0); proc.record(1);
    proc.play(0); if (proc.extra() != "012345") return 7;
    proc.play(1); if (proc.extra() != "301245") return 8;
    juce::MemoryBlock state; proc.getStateInformation(state);
    VoxProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (other.extra() != proc.extra() || other.tapeData(1) != proc.tapeData(1)) return 9;
    proc.play(0);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<msx::Editor*>(editor.get())->content();
    for (int i = 0; i < 150; ++i) { sing(audio, t); proc.processBlock(audio, midi); sing(audio, t); proc.processBlock(audio, midi); sing(audio, t); proc.processBlock(audio, midi); page.tick(); }
    if (!shoot(*editor, "ui.png")) return 10;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 11;
}
