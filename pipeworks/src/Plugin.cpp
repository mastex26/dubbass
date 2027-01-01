// MSX PipeWorks Bass - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "../../msx/Hq.h"
#include "Presets.h"

inline const msx::Spec& pipeSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "PipeWorks Bass", true, {}, {"808 Phonk", "Industrial Reese", "Factory Drones", "Metal Plucks", "Sub Monsters"}, {} };
        for (auto& p : pw::params()) s.params.push_back({p.id, p.name, p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : pw::factory()) s.factory.push_back({p.category, p.name, p.set});
        return s;
    }();
    return spec;
}

class PipeProcessor : public msx::Processor {
public:
    static constexpr int kScope = 512;
    std::atomic<float> gauge { 0 };
    std::array<std::atomic<float>, kScope> scope {};
    std::atomic<int> scopeAt { 0 };
    std::atomic<bool> test { false };

    PipeProcessor() : msx::Processor(pipeSpec()) {}
    void prepareToPlay(double rate, int) override {
        unit.engine.set(values()); unit.prepare(rate, highQuality()); setLatencySamples(unit.latency());
        testLeft = 0; every = juce::jmax(1, int(rate / 2000));
    }
    pw::Values values() const { pw::Values v; for (int i = 0; i < pw::kNumParams; ++i) v[size_t(i)] = value(i); return v; }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        auto& e = unit.engine; e.set(values());
        double bpm = 130, ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) ppq = *q;
        }
        if (test.exchange(false)) { e.noteOn(36, 0.85f); testLeft = int(getSampleRate()); }
        if (testLeft > 0 && (testLeft -= total) <= 0) e.noteOff(36);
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
            if (m.isNoteOn()) e.noteOn(m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff()) e.noteOff(m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff()) e.allOff();
        }
        renderTo(total);
        gauge = e.pressureGauge();
        int at = scopeAt.load();
        for (int i = 0; i < total; ++i) if (++skip >= every) { skip = 0; scope[size_t(at)] = l[i]; at = (at + 1) % kScope; }
        scopeAt = at;
    }
    void audition(const msx::Entry&) override { test = true; }
    juce::AudioProcessorEditor* createEditor() override;
private:
    msx::Hq<pw::Engine> unit;
    int testLeft = 0, every = 24, skip = 0;
};

namespace ui {
using juce::Colour;
const Colour kRust(0xffd9662b), kSteel(0xff9fb0b8), kHazard(0xffffb81f), kRed(0xffe5383b), kGreen(0xff7ee081);
inline msx::Theme pipeTheme() { return {Colour(0xff17181a), Colour(0xff26282a), Colour(0xffe8e3da), Colour(0xffd9662b)}; }

// A valve handwheel: turns with the value, the painted arc shows where it stands.
struct ValveLook : msx::Look {
    ValveLook() : msx::Look(pipeTheme()) {}
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override {
        const auto c = juce::Rectangle<int>(x, y, w, h).toFloat().getCentre();
        const float r = float(juce::jmin(w, h)) * 0.5f - 3;
        const auto colour = s.findColour(juce::Slider::rotarySliderFillColourId);
        juce::Path track, lit;
        track.addCentredArc(c.x, c.y, r, r, 0, a0, a1, true); lit.addCentredArc(c.x, c.y, r, r, 0, a0, a0 + pos * (a1 - a0), true);
        g.setColour(Colour(0x40000000)); g.strokePath(track, juce::PathStrokeType(4));
        g.setColour(colour); g.strokePath(lit, juce::PathStrokeType(4));
        const float wheel = r - 7, turn = pos * juce::MathConstants<float>::twoPi * 1.25f;
        g.setColour(Colour(0x80000000)); g.fillEllipse(c.x - wheel + 2, c.y - wheel + 4, wheel * 2, wheel * 2);
        const float rim = juce::jmax(4.0f, wheel * 0.22f);
        g.setGradientFill({colour.interpolatedWith(Colour(0xff5a4638), 0.45f), c.x, c.y - wheel, Colour(0xff2b211c), c.x, c.y + wheel, false});
        g.drawEllipse(c.x - wheel + rim * 0.5f, c.y - wheel + rim * 0.5f, wheel * 2 - rim, wheel * 2 - rim, rim);
        for (int i = 0; i < 5; ++i) {
            const float a = turn + float(i) * juce::MathConstants<float>::twoPi / 5;
            g.setColour(Colour(0xff6d5647)); g.drawLine({c, c.getPointOnCircumference(wheel - rim * 0.6f, a)}, juce::jmax(3.0f, wheel * 0.14f));
        }
        const auto mark = c.getPointOnCircumference(wheel - rim * 0.5f, turn);
        g.setColour(Colour(0xfff4efe6)); g.fillEllipse(mark.x - 2.5f, mark.y - 2.5f, 5, 5);
        g.setGradientFill({Colour(0xffb9c2c6), c.x - 5, c.y - 7, Colour(0xff4b5154), c.x + 6, c.y + 8, true});
        g.fillEllipse(c.x - wheel * 0.24f, c.y - wheel * 0.24f, wheel * 0.48f, wheel * 0.48f);
    }
};

struct Manometer : juce::Component {
    float value = 0, needle = 0, speed = 0; juce::Random random;
    void update(float target) {
        speed = speed * 0.6f + (target - needle) * 0.3f; needle += speed; value = target;
        if (target > 0.6f) needle += (random.nextFloat() - 0.5f) * (target - 0.6f) * 0.06f;
        needle = juce::jlimit(0.0f, 1.08f, needle);
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto c = getLocalBounds().toFloat().getCentre(); const float r = float(juce::jmin(getWidth(), getHeight())) * 0.5f - 4;
        const float a0 = -2.35f, span = 4.7f;
        g.setGradientFill({Colour(0xff8a7a62), c.x, c.y - r, Colour(0xff2e2821), c.x, c.y + r, false}); g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
        g.setColour(Colour(0xffe9e0cc)); g.fillEllipse(c.x - r + 11, c.y - r + 11, r * 2 - 22, r * 2 - 22);
        juce::Path red; red.addCentredArc(c.x, c.y, r - 22, r - 22, 0, a0 + span * 0.85f, a0 + span, true);
        g.setColour(kRed); g.strokePath(red, juce::PathStrokeType(9));
        g.setColour(Colour(0xff26221c));
        for (int i = 0; i <= 40; ++i) {
            const float a = a0 + span * float(i) / 40; const bool big = i % 5 == 0;
            g.drawLine({c.getPointOnCircumference(r - (big ? 30.0f : 24.0f), a), c.getPointOnCircumference(r - 17, a)}, big ? 2.2f : 1.0f);
        }
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        for (int i = 0; i <= 8; ++i) { const auto p = c.getPointOnCircumference(r - 42, a0 + span * float(i) / 8); g.drawText(juce::String(i), juce::Rectangle<float>(30, 16).withCentre(p), juce::Justification::centred); }
        g.drawText(msx::u8("АТМ"), juce::Rectangle<float>(80, 18).withCentre({c.x, c.y + r * 0.42f}), juce::Justification::centred);
        const float a = a0 + span * needle;
        juce::Path arrow; arrow.addTriangle(c.getPointOnCircumference(r - 24, a), c.getPointOnCircumference(7, a + 1.57f), c.getPointOnCircumference(7, a - 1.57f));
        g.setColour(Colour(0xffb3261e)); g.fillPath(arrow);
        g.setColour(Colour(0xff26221c)); g.fillEllipse(c.x - 9, c.y - 9, 18, 18);
        const float glow = juce::jlimit(0.0f, 1.0f, (needle - 0.8f) * 6);
        if (glow > 0) { g.setColour(kRed.withAlpha(glow * 0.5f)); g.drawEllipse(c.x - r - 2, c.y - r - 2, r * 2 + 4, r * 2 + 4, 4); }
    }
};

struct Seismograph : juce::Component {
    PipeProcessor& proc;
    explicit Seismograph(PipeProcessor& p) : proc(p) {}
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(Colour(0xff0e100e)); g.fillRoundedRectangle(r, 8);
        g.setColour(kGreen.withAlpha(0.12f));
        for (int x = 20; x < getWidth(); x += 20) g.drawVerticalLine(x, 4, r.getHeight() - 4);
        for (int y = 16; y < getHeight(); y += 16) g.drawHorizontalLine(y, 4, r.getWidth() - 4);
        juce::Path wave; const int at = proc.scopeAt.load();
        for (int i = 0; i < PipeProcessor::kScope; ++i) {
            const float x = 4 + (r.getWidth() - 8) * float(i) / (PipeProcessor::kScope - 1);
            const float y = r.getCentreY() - juce::jlimit(-1.0f, 1.0f, proc.scope[size_t((at + i) % PipeProcessor::kScope)].load()) * (r.getHeight() * 0.46f);
            if (i == 0) wave.startNewSubPath(x, y); else wave.lineTo(x, y);
        }
        g.setColour(kGreen.withAlpha(0.25f)); g.strokePath(wave, juce::PathStrokeType(4));
        g.setColour(kGreen); g.strokePath(wave, juce::PathStrokeType(1.3f));
    }
};

struct Page : msx::Page {
    PipeProcessor& pp; ValveLook valves; Manometer meter; Seismograph seismo; juce::Image wall;
    static constexpr int kW = 1100, kH = 760;
    explicit Page(PipeProcessor& p) : msx::Page(p, pipeTheme(), kW, kH), pp(p), seismo(p) {
        using namespace pw;
        auto knob = [&](int index, int x, int y, Colour c, int w = 92, int h = 96) {
            control(index, {x, y, w, h}, c); knobs.getLast()->slider.setLookAndFeel(&valves);
        };
        // sub
        control(SubWave, {28, 148, 180, 28}, kHazard);
        knob(SubLevel, 24, 192, kHazard); knob(Warmth, 120, 192, kHazard); knob(Split, 216, 192, kHazard); knob(Punch, 312, 192, kRed);
        // body and pipes
        knob(Reese, 708, 144, kRust); knob(Detune, 804, 144, kRust); knob(Drift, 900, 144, kRust);
        control(Material, {700, 252, 180, 28}, kSteel); control(PipeMode, {892, 252, 180, 28}, kSteel);
        knob(Pipes, 708, 294, kSteel); knob(PipeSize, 804, 294, kSteel); knob(PipeRing, 900, 294, kSteel);
        // noise and filters
        control(NoiseType, {28, 348, 180, 28}, kSteel); control(FilterPos, {216, 348, 180, 28}, kSteel);
        knob(Noise, 24, 396, kSteel); knob(Cutoff, 120, 396, kGreen); knob(Reso, 216, 396, kGreen); knob(Notch, 312, 396, kGreen);
        knob(Formant, 72, 508, kGreen); knob(Vowel, 168, 508, kGreen); knob(Loft, 264, 508, kSteel);
        // LFOs
        for (int i = 0; i < 2; ++i) {
            const int y = 460 + i * 96, base = i == 0 ? Lfo1Rate : Lfo2Rate;
            control(base, {700, y + 14, 92, 28}, kHazard); control(base + 3, {700, y + 48, 116, 28}, kHazard);
            knob(base + 1, 850, y, kHazard, 90, 90); knob(base + 2, 950, y, kHazard, 90, 90);
        }
        // pressure
        knob(Pressure, 475, 430, kRed, 150, 158);
        control(Character, {450, 596, 200, 30}, kRed); control(Style, {450, 632, 200, 30}, kRed);
        // envelope strip
        knob(Decay, 24, 668, kRust, 84, 86); knob(Release, 112, 668, kRust, 84, 86); knob(Glide, 200, 668, kRust, 84, 86);
        control(Legato, {300, 696, 110, 28}, kRust); control(VelSens, {430, 696, 120, 28}, kRust);
        button(msx::u8("▶ Тест C"), {700, 694, 110, 32}, [this] { pp.test = true; });
        knob(Volume, 980, 668, kSteel, 84, 86);
        addAndMakeVisible(meter); meter.setBounds(430, 104, 240, 240);
        addAndMakeVisible(seismo); seismo.setBounds(430, 348, 240, 74);
        browser.toFront(false); about.toFront(false);
        makeWall();
    }
    ~Page() override { for (auto* k : knobs) k->slider.setLookAndFeel(nullptr); }
    void tick() override { msx::Page::tick(); meter.update(pp.gauge.load()); seismo.repaint(); }

    static void tube(juce::Graphics& g, juce::Rectangle<float> r, bool flat) {
        const Colour dark(0xff2a1a12), light(0xffa6603a);
        juce::ColourGradient grad(dark, r.getX(), r.getY(), dark, flat ? r.getX() : r.getRight(), flat ? r.getBottom() : r.getY(), false);
        grad.addColour(0.35, light);
        g.setGradientFill(grad); g.fillRect(r);
        const float len = flat ? r.getWidth() : r.getHeight();
        for (float at = 40; at < len - 20; at += 210) {
            const auto flange = flat ? juce::Rectangle<float>(r.getX() + at, r.getY() - 3, 12, r.getHeight() + 6) : juce::Rectangle<float>(r.getX() - 3, r.getY() + at, r.getWidth() + 6, 12);
            g.setColour(Colour(0xff4a3226)); g.fillRoundedRectangle(flange, 2);
            g.setColour(Colour(0xffc08a64)); g.fillEllipse(flange.getX() + 3, flange.getY() + 2, 3, 3);
        }
    }
    void makeWall() {
        wall = juce::Image(juce::Image::RGB, kW, kH, true);
        juce::Graphics g(wall); juce::Random rnd(1977);
        g.setGradientFill({Colour(0xff45443f), 550, 100, Colour(0xff1b1b1a), 0, float(kH), true}); g.fillAll();
        for (int i = 0; i < 9000; ++i) {                                 // concrete grain
            g.setColour((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.03f + rnd.nextFloat() * 0.05f));
            const float s = 1 + rnd.nextFloat() * rnd.nextFloat() * 4;
            g.fillEllipse(rnd.nextFloat() * kW, rnd.nextFloat() * kH, s, s);
        }
        for (int i = 0; i < 26; ++i) {                                   // rust streaks
            const float x = rnd.nextFloat() * kW, y = rnd.nextFloat() * kH;
            g.setGradientFill({Colour(0x508a3f1c), x, y, Colour(0x008a3f1c), x, y + 60 + rnd.nextFloat() * 160, false});
            g.fillRect(x, y, 2 + rnd.nextFloat() * 9, 220.0f);
        }
        for (float x = 137; x < kW; x += 275) { g.setColour(Colour(0x40000000)); g.fillRect(x, 32.0f, 2.0f, float(kH)); }
        tube(g, {0, 94, float(kW), 12}, true); tube(g, {0, 654, float(kW), 12}, true);
        tube(g, {417, 100, 10, 556}, false); tube(g, {673, 100, 10, 556}, false);
        auto plate = [&](juce::Rectangle<int> r, const char* name) {
            const auto f = r.toFloat();
            g.setColour(Colour(0xd0202123)); g.fillRoundedRectangle(f, 6);
            g.setColour(Colour(0xff55585a)); g.drawRoundedRectangle(f, 6, 1.5f);
            for (auto p : {f.getTopLeft().translated(9, 9), f.getTopRight().translated(-9, 9), f.getBottomLeft().translated(9, -9), f.getBottomRight().translated(-9, -9)}) {
                g.setColour(Colour(0xff7c8184)); g.fillEllipse(p.x - 3.5f, p.y - 3.5f, 7, 7);
                g.setColour(Colour(0xff34373a)); g.drawLine(p.x - 2.5f, p.y + 1, p.x + 2.5f, p.y - 1, 1.2f);
            }
            g.setColour(kHazard); g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
            g.drawText(msx::u8(name), r.getX() + 22, r.getY() + 7, r.getWidth() - 44, 18, juce::Justification::centredLeft);
        };
        plate({14, 114, 396, 188}, "ФУНДАМЕНТ · САБ В МОНО");
        plate({14, 314, 396, 332}, "ЦЕХ · ШУМ И ФИЛЬТРЫ");
        plate({690, 114, 396, 288}, "ТЕЛО · ТРУБОПРОВОД");
        plate({690, 428, 396, 218}, "МОТОР И НАСОС · LFO");
        g.setColour(Colour(0xd0202123)); g.fillRoundedRectangle(430, 428, 240, 218, 6);
        g.setColour(Colour(0xff111112)); g.fillRect(0, 668, kW, kH - 668);
        for (int x = 0; x < kW; x += 28) {                                // hazard tape
            juce::Path s; s.addQuadrilateral(float(x), 752, float(x + 14), 752, float(x + 22), 760, float(x + 8), 760);
            g.setColour(kHazard); g.fillPath(s);
        }
    }
    void paint(juce::Graphics& g) override {
        g.drawImageAt(wall, 0, 0);
        paintBar(g);
        g.setFont(juce::Font(juce::FontOptions(46.0f, juce::Font::bold)));
        g.setColour(juce::Colours::black.withAlpha(0.6f)); g.drawText("PIPEWORKS", 27, 39, 360, 56, juce::Justification::centredLeft);
        g.setColour(Colour(0xfff1e9dc)); g.drawText("PIPEWORKS", 24, 36, 360, 56, juce::Justification::centredLeft);
        g.setColour(kRust); g.drawText("BASS", 306, 36, 160, 56, juce::Justification::centredLeft);
        g.setColour(pipeTheme().text.withAlpha(0.75f)); g.setFont(13.0f);
        g.drawText(msx::u8("Просто ставь ноты в пианоролл. Саб живёт на C1–C3 (FL: C3–C5)."), 620, 54, 460, 20, juce::Justification::centredRight);
    }
};
}

juce::AudioProcessorEditor* PipeProcessor::createEditor() {
    return new msx::Editor(*this, ui::pipeTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PipeProcessor(); }
