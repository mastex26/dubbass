// CI check: presets on disk, audio through the plugin, state round trip, pictures of the window.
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
    PolyProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-poly-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    const auto list = proc.scan();
    if (list.size() != pc::factory().size()) return 2;
    for (auto& e : list) if (!proc.load(e)) return 3;
    const auto wanted = proc.current();
    if (!proc.save("check", "FX")) return 4;
    proc.stepPreset(1); if (!proc.load({dir.getChildFile("FX/check.msxpreset"), "FX", "check"})) return 5;
    for (int i = 0; i < pc::kNumParams; ++i) if (std::abs(proc.current()[size_t(i)] - wanted[size_t(i)]) > 0.011f) return 6;
    dir.getChildFile("FX/check.msxpreset").deleteFile();
    proc.load(list[0]);
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0;
    for (int n : {48, 55, 63}) midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);
    for (int i = 0; i < 40; ++i) { proc.processBlock(audio, midi); midi.clear(); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); }
    if (peak < 0.05f || peak > 0.97f) return 7;
    juce::MemoryBlock state; proc.getStateInformation(state);
    PolyProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (other.presetName != proc.presetName) return 8;
    PolyEditor editor(proc);
    auto* panel = dynamic_cast<ui::Panel*>(editor.getChildComponent(0));
    for (int i = 0; panel == nullptr && i < editor.getNumChildComponents(); ++i) panel = dynamic_cast<ui::Panel*>(editor.getChildComponent(i));
    if (panel == nullptr) return 9;
    for (int i = 0; i < 8; ++i) panel->tick();
    if (!shoot(editor, "ui.png")) return 10;
    editor.showBrowser();
    return shoot(editor, "browser.png") ? 0 : 11;
}
