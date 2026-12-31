// MSX ChromaDust - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "Presets.h"

inline const msx::Spec& dustSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "ChromaDust", true, {}, {"Atmos", "Risers", "Impacts", "Fills", "Kits"}, {} };
        for (auto& p : dust::params()) s.params.push_back({p.id, p.name, p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : dust::factory()) s.factory.push_back({p.category, p.name, p.set});
        return s;
    }();
    return spec;
}

class DustProcessor : public msx::Processor {
public:
    std::atomic<float> glow { 0 }, rising { -1 };
    std::atomic<int> impacts { 0 }, hits { 0 };
    std::atomic<double> hostBpm { 128 };
    std::array<std::atomic<bool>, dust::kModules> play {}, halt {};          // requests from the window

    DustProcessor() : msx::Processor(dustSpec()) {}
    void prepareToPlay(double rate, int) override { unit.engine.set(values()); unit.prepare(rate, highQuality()); setLatencySamples(unit.latency()); }
    dust::Values values() const { dust::Values v; for (int i = 0; i < dust::kNumParams; ++i) v[size_t(i)] = value(i); return v; }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        auto& e = unit.engine; e.set(values());
        double bpm = hostBpm.load(), ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) ppq = *q;
        }
        hostBpm = bpm;
        for (int m = 0; m < dust::kModules; ++m) {
            if (play[size_t(m)].exchange(false)) e.start(dust::Module(m));
            if (halt[size_t(m)].exchange(false)) e.stop(dust::Module(m));
        }
        float* l = buffer.getWritePointer(0); float* r = buffer.getWritePointer(1);
        int done = 0;
        auto renderTo = [&](int to) {
            if (to <= done) return;
            unit.process(l + done, r + done, to - done, bpm, ppq < 0 ? -1.0 : ppq + done * bpm / (60 * getSampleRate()));
            done = to;
        };
        for (const auto meta : midi) {
            renderTo(juce::jlimit(0, total, meta.samplePosition));
            const auto m = meta.getMessage();
            if (m.isNoteOn()) e.noteOn(m.getNoteNumber());
            else if (m.isNoteOff()) e.noteOff(m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff()) e.stopAll();
        }
        renderTo(total);
        glow = e.atmosGlow(); rising = e.riserProgress(); impacts = e.impacts(); hits = e.fillHits();
    }
    void audition(const msx::Entry& entry) override {
        const int m = entry.category == "Atmos" ? dust::Atmos : entry.category == "Risers" ? dust::Riser : entry.category == "Fills" ? dust::Fill : dust::Impact;
        for (auto& h : halt) h = true;
        play[size_t(m)] = true;
    }
    // renders one module to a WAV in the temp folder, ready to be dragged into the playlist
    juce::File renderWav(dust::Module m) {
        static const char* names[4] = {"Atmos", "Riser", "Impact", "Fill"};
        const double rate = getSampleRate() > 0 ? getSampleRate() : 44100;
        const auto clip = dust::renderClip(values(), m, hostBpm.load(), rate);
        auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MSX ChromaDust")
                        .getNonexistentChildFile(juce::String("ChromaDust ") + names[m] + " " + juce::String(juce::roundToInt(hostBpm.load())) + "bpm", ".wav", false);
        file.getParentDirectory().createDirectory();
        juce::AudioBuffer<float> audio(2, int(clip.l.size()));
        audio.copyFrom(0, 0, clip.l.data(), int(clip.l.size())); audio.copyFrom(1, 0, clip.r.data(), int(clip.r.size()));
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (stream == nullptr) return {};
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        return writer && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()) ? file : juce::File();
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    dust::Unit unit;
};

namespace ui {
using juce::Colour;
const Colour kModule[4] = {Colour(0xff39d7ff), Colour(0xffc86bff), Colour(0xffff5c6c), Colour(0xffffc83d)};
inline msx::Theme dustTheme() { return {Colour(0xff0a0b14), Colour(0xff171a2b), Colour(0xffe6e9ff), Colour(0xff8f7bff)}; }

// 400 motes: drift with the atmosphere, spiral in with the riser, burst on impacts, flash with fills.
struct Dust : juce::Component {
    DustProcessor& proc;
    struct Mote { float x, y, vx, vy, size, flash; int colour; };
    std::array<Mote, 400> motes; juce::Random random { 7 }; int seenImpacts = 0, seenHits = 0; float shock = 0, pulse = 0;
    explicit Dust(DustProcessor& p) : proc(p) {
        setInterceptsMouseClicks(false, false);
        for (auto& m : motes) m = {random.nextFloat() * 1100, random.nextFloat() * 700, 0, 0, 1.0f + random.nextFloat() * random.nextFloat() * 4, 0, random.nextInt(4)};
    }
    void update() {
        const float cx = getWidth() * 0.5f, cy = getHeight() * 0.42f, rise = proc.rising.load();
        pulse += (proc.glow.load() - pulse) * 0.5f;
        const int imp = proc.impacts.load(), hit = proc.hits.load();
        const bool boom = imp != seenImpacts; seenImpacts = imp;
        const bool flash = hit != seenHits; seenHits = hit;
        if (boom) shock = 1; shock *= 0.93f;
        for (auto& m : motes) {
            float dx = m.x - cx, dy = m.y - cy; const float d = std::sqrt(dx * dx + dy * dy) + 1; dx /= d; dy /= d;
            m.vx += (random.nextFloat() - 0.5f) * (0.08f + pulse * 0.6f); m.vy += (random.nextFloat() - 0.5f) * (0.08f + pulse * 0.6f) - 0.004f;
            if (rise >= 0) { const float pull = 0.1f + rise * rise * 1.4f; m.vx += -dx * pull * juce::jmin(1.0f, d / 140) - dy * pull * 1.5f; m.vy += -dy * pull * juce::jmin(1.0f, d / 140) + dx * pull * 1.5f; }
            if (boom) { const float kick = 8 + random.nextFloat() * 18; m.vx += dx * kick; m.vy += dy * kick; m.flash = 1; }
            if (flash && random.nextInt(6) == 0) { m.flash = 1; m.vx += (random.nextFloat() - 0.5f) * 9; m.vy += (random.nextFloat() - 0.5f) * 9; }
            m.vx *= 0.94f; m.vy *= 0.94f; m.x += m.vx; m.y += m.vy; m.flash *= 0.9f;
            if (m.x < -10) m.x += getWidth() + 20; if (m.x > getWidth() + 10) m.x -= getWidth() + 20;
            if (m.y < -10) m.y += getHeight() + 20; if (m.y > getHeight() + 10) m.y -= getHeight() + 20;
        }
        repaint();
    }
    void paint(juce::Graphics& g) override {
        if (shock > 0.02f) { const float r = (1 - shock) * 900 + 20; g.setColour(kModule[2].withAlpha(shock * 0.5f)); g.drawEllipse(getWidth() * 0.5f - r, getHeight() * 0.42f - r, r * 2, r * 2, 2 + shock * 10); }
        for (auto& m : motes) {
            const float s = m.size * (1 + pulse * 0.6f + m.flash * 1.5f), a = juce::jmin(1.0f, 0.3f + pulse * 0.4f + m.flash);
            g.setColour(kModule[m.colour].withAlpha(a * 0.14f)); g.fillEllipse(m.x - s * 2, m.y - s * 2, s * 4, s * 4);
            g.setColour(kModule[m.colour].withAlpha(a)); g.fillEllipse(m.x - s * 0.5f, m.y - s * 0.5f, s, s);
        }
    }
};

struct DragWav : juce::TextButton {
    DustProcessor& proc; dust::Module module; bool started = false;
    DragWav(DustProcessor& p, dust::Module m) : juce::TextButton("DRAG WAV"), proc(p), module(m) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void mouseDown(const juce::MouseEvent& e) override { started = false; juce::TextButton::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (started || e.getDistanceFromDragStart() < 6) return;
        started = true;
        const auto file = proc.renderWav(module);
        if (file.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this);
    }
};

struct Page : msx::Page {
    DustProcessor& dp; Dust dustLayer; juce::OwnedArray<DragWav> drags;
    static constexpr int kW = 1100, kH = 700, kPanelY = 196;
    explicit Page(DustProcessor& p) : msx::Page(p, dustTheme(), kW, kH), dp(p), dustLayer(p) {
        addAndMakeVisible(dustLayer); dustLayer.setBounds(0, 32, kW, kH - 32); dustLayer.toBack();
        using namespace dust;
        control(Key, {306, 148, 100, 28}, kModule[0]); control(Auto, {414, 148, 190, 28}, kModule[0]);
        const int autos[4] = {AutoAtm, AutoRise, AutoHit, AutoFill};
        for (int i = 0; i < 4; ++i) control(autos[i], {24 + i * 270, kPanelY + 366, 160, 26}, kModule[i]);
        for (int m = 0; m < 4; ++m) {
            const int x = 14 + m * 270; const auto c = kModule[m];
            button(msx::u8("▶ PLAY"), {x + 12, kPanelY + 36, 78, 30}, [this, m] { dp.play[size_t(m)] = true; });
            button(msx::u8("■"), {x + 96, kPanelY + 36, 34, 30}, [this, m] { dp.halt[size_t(m)] = true; });
            if (m != Atmos) { auto* d = drags.add(new DragWav(dp, Module(m))); addAndMakeVisible(d); d->setBounds(x + 150, kPanelY + 36, 100, 30); }
            auto knob = [&](int index, int col, int row) { control(index, {x + 10 + col * 82, kPanelY + 122 + row * 108, 80, 96}, c); };
            auto box = [&](int index) { control(index, {x + 12, kPanelY + 76, 238, 30}, c); };
            if (m == Atmos) { box(AtmType); control(Gate, {x + 12, kPanelY + 330, 238, 28}, c); knob(AtmTone, 0, 0); knob(AtmDensity, 1, 0); knob(AtmLevel, 2, 0); knob(GateDepth, 1, 1); }
            if (m == Riser) { box(RiseLen); control(RiseCut, {x + 12, kPanelY + 330, 238, 28}, c); knob(RiseStart, 0, 0); knob(RiseEnd, 1, 0); knob(RiseLevel, 2, 0); knob(RisePitch, 0, 1); knob(RiseNoise, 1, 1); }
            if (m == Impact) { knob(HitDecay, 0, 0); knob(HitSub, 1, 0); knob(HitLevel, 2, 0); knob(HitBurst, 0, 1); knob(HitTail, 1, 1); }
            if (m == Fill) { box(FillPattern); control(FillLen, {x + 12, kPanelY + 330, 238, 28}, c); knob(FillTone, 0, 0); knob(Grime, 1, 0); knob(FillLevel, 2, 0); }
        }
        control(Space, {860, 62, 96, 108}, dustTheme().accent); control(Volume, {970, 62, 96, 108}, dustTheme().accent);
        browser.toFront(false); about.toFront(false);
    }
    void tick() override { msx::Page::tick(); dustLayer.update(); }
    void paint(juce::Graphics& g) override {
        g.setGradientFill({Colour(0xff151233), getWidth() * 0.5f, 120, Colour(0xff05060c), getWidth() * 0.5f, float(getHeight()), true}); g.fillAll();
        paintBar(g);
        g.setFont(juce::Font(juce::FontOptions(64.0f, juce::Font::bold)));
        g.setGradientFill({kModule[0], 30, 0, kModule[1], 500, 0, false}); g.drawText("ChromaDust", 24, 50, 500, 80, juce::Justification::centredLeft);
        g.setColour(dustTheme().text.withAlpha(0.6f)); g.setFont(13.0f);
        g.drawText(msx::u8("Пианоролл FL:  C3 атмосфера · C4 разгон · C5 удар · C6 филл"), 28, 122, 500, 18, juce::Justification::centredLeft);
        g.drawText(msx::u8("Тональность и авто-структура"), 28, 152, 270, 20, juce::Justification::centredLeft);
        const char* names[4] = {"АТМОСФЕРА", "РАЗГОН", "УДАР", "ФИЛЛ"};
        for (int m = 0; m < 4; ++m) {
            const juce::Rectangle<float> r(float(14 + m * 270), float(kPanelY), 262, 400);
            g.setColour(Colour(0xb0121428)); g.fillRoundedRectangle(r, 14);
            g.setColour(kModule[m].withAlpha(0.55f)); g.drawRoundedRectangle(r, 14, 1.2f);
            g.setColour(kModule[m]); g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
            g.drawText(msx::u8(names[m]), r.reduced(14, 8).removeFromTop(20), juce::Justification::centredLeft);
        }
        g.setColour(dustTheme().text.withAlpha(0.6f)); g.setFont(13.0f);
        g.drawText(msx::u8("Переключатели внизу панелей включают модуль в авто-структуре. Она работает, когда в FL идёт воспроизведение."), 14, getHeight() - 42, getWidth() - 28, 20, juce::Justification::centred);
    }
};
}

juce::AudioProcessorEditor* DustProcessor::createEditor() {
    return new msx::Editor(*this, ui::dustTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DustProcessor(); }
