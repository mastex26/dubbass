// CI check: presets and readable names, listening, file analysis, master export, state round trip, audio cost, pictures.
#include "../src/Plugin.cpp"
#include <cstdio>
#define CHECKPOINT(n) do { std::printf("step %s\n", n); std::fflush(stdout); } while (false)
static bool shoot(juce::Component& c, const char* name) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds());
    auto out = juce::File::getCurrentWorkingDirectory().getChildFile(name);
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream);
}
static void play(juce::AudioBuffer<float>& b, int& t) {
    static juce::Random rnd(5); static float soft = 0;
    for (int i = 0; i < b.getNumSamples(); ++i, ++t) {
        const double s = t / 44100.0, beat = std::fmod(s, 0.5), half = std::fmod(s, 0.25);
        const float kick = float(std::sin(6.2831853 * (50 * beat + 2.5 * (1 - std::exp(-beat * 35)))) * std::exp(-beat * 9)) * 0.22f;
        const float hat = (rnd.nextFloat() - 0.5f) * float(std::exp(-half * 55)) * 0.05f;
        soft += (rnd.nextFloat() - 0.5f - soft) * 0.06f;
        const float pad = float(std::sin(1382.3 * s) + std::sin(1740.4 * s) + std::sin(2073.5 * s)) * 0.02f;
        const float lift = (int(s / 12) % 2) ? 1.6f : 0.7f;
        b.setSample(0, i, (kick + hat + pad + soft * 0.15f) * lift); b.setSample(1, i, (kick + hat * 0.5f + pad * 0.7f + soft * 0.15f) * lift);
    }
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    NeonProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-neon-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    const auto list = proc.scan();
    if (list.size() != neon::factory().size()) return 2;
    for (auto& e : list) if (!proc.load(e)) return 3;
    for (auto& e : list) if (e.name == msx::u8("Trap с жирным низом")) proc.load(e);
    CHECKPOINT("listen");
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; int t = 0;
    proc.startListening();
    for (int i = 0; i < 44100 * 48 / 512; ++i) { play(audio, t); proc.processBlock(audio, midi); }
    proc.stopListening();
    auto wait = [&] { for (int i = 0; i < 6000 && proc.busy(); ++i) { juce::Thread::sleep(20); juce::MessageManager::getInstance()->runDispatchLoopUntil(20); } return !proc.busy(); };
    if (!wait() || !proc.track.ok) return 4;
    std::printf("%s\n", proc.status.toRawUTF8());
    if (std::fabs(proc.track.result - neon::targetLufs(proc.values())) > 1.0f) return 5;
    CHECKPOINT("export");
    const auto master = dir.getChildFile("master.wav");
    proc.exportMaster(master);
    if (!wait() || master.getSize() < 44100 * 40 * 6) return 6;
    CHECKPOINT("file");
    proc.openTrack(master);
    if (!wait() || !proc.track.ok) return 7;
    proc.openReference(master);
    if (!wait() || !proc.reference.ok) return 8;
    CHECKPOINT("audio");
    for (auto& e : list) if (e.name == msx::u8("Trap с жирным низом")) proc.load(e);
    float peak = 0; const auto begun = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 800; ++i) { play(audio, t); proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); }
    std::printf("audio cost: %.1f%% of one core\n", (juce::Time::getMillisecondCounterHiRes() - begun) / (800 * 512 / 44.1) * 100);
    if (peak < 0.1f || peak > 0.99f) return 9;
    juce::MemoryBlock state; proc.getStateInformation(state);
    NeonProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (!other.track.ok || std::fabs(other.track.lufs - proc.track.lufs) > 0.1f) return 10;
    CHECKPOINT("editor");
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<msx::Editor*>(editor.get())->content();
    for (int i = 0; i < 30; ++i) { play(audio, t); proc.processBlock(audio, midi); page.tick(); }
    if (!shoot(*editor, "ui.png")) return 11;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 12;
}
