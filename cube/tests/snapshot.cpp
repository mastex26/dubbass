// CI check: presets on disk, patterns, live MIDI, .mid export, state round trip, pictures of the window.
#include "../src/Plugin.cpp"
#include <cstdio>
#define STEP(name) do { std::printf("step: %s\n", name); std::fflush(stdout); } while (false)
static bool shoot(juce::Component& c, const char* name) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds());
    auto out = juce::File::getCurrentWorkingDirectory().getChildFile(name);
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream);
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    STEP("construct");
    CubeProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-cube-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    STEP("scan");
    const auto list = proc.scan();
    if (list.size() != cube::factory().size()) return 2;
    for (auto& e : list) { if (!proc.load(e)) return 3; proc.sync(); if (proc.pattern().empty()) return 4; }
    for (auto& e : list) if (e.name == msx::u8("Аккорды 2000-х")) proc.load(e);
    proc.sync();

    STEP("play");
    proc.prepareToPlay(44100, 512);
    proc.play = true;
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0; int ons = 0, offs = 0;
    for (int i = 0; i < 900; ++i) {
        midi.clear(); proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512));
        for (const auto m : midi) { if (m.getMessage().isNoteOn()) ++ons; if (m.getMessage().isNoteOff()) ++offs; }
    }
    proc.play = false; midi.clear(); proc.processBlock(audio, midi);
    for (const auto m : midi) if (m.getMessage().isNoteOff()) ++offs;
    if (peak < 0.05f || peak > 0.97f) return 5;
    if (ons < int(proc.pattern().size()) || offs < ons) return 6;

    STEP("midi file");
    const auto file = proc.writeMidi();
    juce::MidiFile read; juce::FileInputStream in(file);
    if (!in.openedOk() || !read.readFrom(in) || read.getNumTracks() != 1) return 7;
    int written = 0; for (auto* e : *read.getTrack(0)) if (e->message.isNoteOn()) ++written;
    if (written != int(proc.pattern().size())) return 8;

    STEP("history and state");
    const auto before = cube::pack(proc.pattern());
    proc.newPattern(); const auto second = cube::pack(proc.pattern());
    if (second == before) return 9;
    proc.step(-1); if (cube::pack(proc.pattern()) != before) return 10;
    proc.step(1); if (cube::pack(proc.pattern()) != second) return 11;
    proc.mutateNow();
    auto edited = proc.pattern(); edited.pop_back(); proc.commit(edited); proc.toggleLock(0);
    juce::MemoryBlock state; proc.getStateInformation(state);
    CubeProcessor other; other.setStateInformation(state.getData(), int(state.getSize())); other.sync();
    if (cube::pack(other.pattern()) != cube::pack(proc.pattern()) || other.lockedBars() != 1 || other.presetName != proc.presetName) return 12;

    STEP("editor");
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<msx::Editor*>(editor.get())->content();
    STEP("tick");
    for (int i = 0; i < 30; ++i) page.tick();
    STEP("shoot");
    if (!shoot(*editor, "ui.png")) return 13;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 14;
}
