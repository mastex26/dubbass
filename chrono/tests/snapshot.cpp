// CI check: presets on disk, audio, rings and state round trip, pictures of the window.
#include "../src/Plugin.cpp"
static bool shoot(juce::Component& c, const char* name) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds());
    auto out = juce::File::getCurrentWorkingDirectory().getChildFile(name);
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream);
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    ChronoProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-chrono-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    const auto list = proc.scan();
    if (list.size() != chrono_fx::factory().size()) return 2;
    for (auto& e : list) if (!proc.load(e) || proc.extra().isEmpty()) return 3;
    for (auto& e : list) if (e.name == msx::u8("Дроп-рубка")) proc.load(e);
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0; int t = 0;
    for (int i = 0; i < 200; ++i) {
        for (int s = 0; s < 512; ++s, ++t) for (int c = 0; c < 2; ++c) audio.setSample(c, s, 0.4f * std::sin(t * 0.02f));
        proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512));
    }
    if (peak < 0.1f || peak > 0.97f) return 5;
    auto pat = proc.patterns(); pat.v[3][0] = 0.5f; std::swap(pat.order[0], pat.order[1]); proc.setPatterns(pat);
    juce::MemoryBlock state; proc.getStateInformation(state);
    ChronoProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (other.extra() != proc.extra() || other.presetName != proc.presetName) return 6;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<msx::Editor*>(editor.get())->content();
    for (int i = 0; i < 20; ++i) page.tick();
    if (!shoot(*editor, "ui.png")) return 7;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 8;
}
