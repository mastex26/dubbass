// CI check: profiles on disk, live analysis, file analysis, report, pictures of the window.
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
// forty seconds of a loop with a muddy stretch and a phasey stretch
static void fill(juce::AudioBuffer<float>& b, int start, juce::Random& rnd, bool second) {
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = (start + i) / 44100.0, beat = std::fmod(t, 0.5), half = std::fmod(t, 0.25);
        const float kick = float(std::sin(juce::MathConstants<double>::twoPi * (50 * beat + 2.5 * (1 - std::exp(-beat * 35)))) * std::exp(-beat * 10)) * 0.35f;
        const float hat = (rnd.nextFloat() - 0.5f) * float(std::exp(-half * 60)) * 0.08f;
        float pad = float(std::sin(2764.6 * t) + std::sin(3487.2 * t) + std::sin(6905.8 * t)) * 0.025f;
        if (!second && t > 12 && t < 18) pad += float(std::sin(1759.3 * t) + std::sin(2074.0 * t)) * 0.16f;
        float r = kick + hat * 0.6f + pad;
        if (t > 27 && t < 31) r = second ? r : -r;
        b.setSample(0, i, kick + hat + pad); b.setSample(1, i, r);
    }
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    STEP("construct");
    AuditProcessor proc;
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("msx-audit-test");
    dir.deleteRecursively(); proc.setRoot(dir); proc.ensureFactory();
    const auto list = proc.scan();
    if (int(list.size()) != int(proc.spec.factory.size())) return 2;
    for (auto& e : list) if (!proc.load(e)) return 3;
    for (auto& e : list) if (e.name == msx::u8("Универсальный мастер")) proc.load(e);
    STEP("live");
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; juce::Random rnd(3);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) proc.resetSession();
        for (int at = 0; at < 44100 * 40; at += 512) { fill(audio, at, rnd, pass == 1); proc.processBlock(audio, midi); if (at % (512 * 64) == 0) proc.drain(); }
        proc.drain();
    }
    if (proc.session.size() < 35 || proc.previous.size() < 35) return 4;
    STEP("file");
    const auto wavFile = dir.getChildFile("loop.wav");
    {
        std::unique_ptr<juce::OutputStream> stream = wavFile.createOutputStream();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(44100).withNumChannels(2).withBitsPerSample(24));
        juce::Random r2(3);
        for (int at = 0; at < 44100 * 10; at += 512) { fill(audio, at, r2, false); writer->writeFromAudioSampleBuffer(audio, 0, 512); }
    }
    if (AuditProcessor::analyseFile(wavFile, proc.profile()).size() < 9) return 5;
    // show the first run on top of the second, so the picture has problems to point at
    std::swap(proc.session, proc.previous); ++proc.revision;
    if (!proc.report().contains("%:")) return 6;
    STEP("editor");
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    auto& page = static_cast<ui::Page&>(static_cast<msx::Editor*>(editor.get())->content());
    page.term.selected = 29;
    for (int i = 0; i < 5; ++i) page.tick();
    STEP("shoot");
    if (!shoot(*editor, "ui.png")) return 7;
    page.openBrowser(true);
    return shoot(*editor, "browser.png") ? 0 : 8;
}
