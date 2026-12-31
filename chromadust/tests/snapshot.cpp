// CI check: presets on disk, audio, WAV render, state round trip, pictures of the window.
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
    DustProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-dust-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    const auto list = proc.scan();
    if (list.size() != dust::factory().size()) return 2;
    for (auto& e : list) if (!proc.load(e)) return 3;
    proc.prepareToPlay(44100, 512);
    for (int m = 1; m < 4; ++m) if (!proc.renderWav(dust::Module(m)).existsAsFile()) return 4;
    proc.load(list[0]);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    for (int i = 0; i < 40; ++i) { proc.processBlock(audio, midi); midi.clear(); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); }
    if (peak < 0.1f || peak > 0.97f) return 5;
    juce::MemoryBlock state; proc.getStateInformation(state);
    DustProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (other.presetName != proc.presetName) return 6;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<msx::Editor*>(editor.get())->content();
    proc.glow = 0.5f;
    for (int i = 0; i < 30; ++i) page.tick();
    if (!shoot(*editor, "ui.png")) return 7;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 8;
}
