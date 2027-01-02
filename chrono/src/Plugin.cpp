// MSX ChronoFill FX - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "Presets.h"

inline const msx::Spec& chronoSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "ChronoFill FX", false, {}, {"Сайдчейн и Кач", "Тяжелые Дроп-Глитчи", "Остановки и Переходы", "Космос и Спектрал", "Фонк/Трэп-рубка", "Индастриал-деформация"}, {} };
        for (auto& p : chrono_fx::params()) s.params.push_back({p.id, p.name, p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : chrono_fx::factory()) s.factory.push_back({p.category, p.name, p.set, p.patterns});
        return s;
    }();
    return spec;
}

class ChronoProcessor : public msx::Processor {
public:
    std::array<std::atomic<float>, chrono_fx::kModules> glow {};
    std::atomic<double> beat { 0 };

    ChronoProcessor() : msx::Processor(chronoSpec()) { applyExtra(chrono_fx::factory()[0].patterns); apply(valuesFor(spec.factory[0])); undo.clearUndoHistory(); }

    // the drawn rings live in the parameter tree, so projects and Undo keep them
    juce::String extra() const override { return state.state.getProperty("rings", juce::String()).toString(); }
    void applyExtra(const juce::String& s) override { state.state.setProperty("rings", s, &undo); sync(); }
    chrono_fx::Patterns patterns() const { return chrono_fx::Patterns::parse(extra().toStdString()); }
    void setPatterns(const chrono_fx::Patterns& p) { applyExtra(juce::String(p.text())); }
    void sync() {
        const auto s = extra();
        if (s == seen) return;
        seen = s;
        const auto parsed = chrono_fx::Patterns::parse(s.toStdString());
        const juce::SpinLock::ScopedLockType l(lock); shared = parsed;
    }

    chrono_fx::Values values() const { chrono_fx::Values v; for (int i = 0; i < chrono_fx::kNumParams; ++i) v[size_t(i)] = value(i); return v; }
    void prepareToPlay(double rate, int) override {
        engine.set(values()); engine.prepare(rate, highQuality()); setLatencySamples(engine.latency());
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        double bpm = 128, ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) ppq = juce::jmax(0.0, *q);
        }
        { const juce::SpinLock::ScopedTryLockType l(lock); if (l.isLocked()) live = shared; }
        engine.set(values());
        engine.process(buffer.getWritePointer(0), buffer.getWritePointer(1), total, bpm, ppq, live);
        for (int m = 0; m < chrono_fx::kModules; ++m) glow[size_t(m)] = engine.level(m);
        beat = engine.beatPosition();
    }
    void setStateInformation(const void* data, int size) override { msx::Processor::setStateInformation(data, size); sync(); }
    juce::AudioProcessorEditor* createEditor() override;
private:
    chrono_fx::Engine engine; chrono_fx::Patterns shared, live; juce::SpinLock lock; juce::String seen; 
};

namespace ui {
using juce::Colour;
using namespace chrono_fx;
const Colour kRing[kModules] = {Colour(0xffff4d6d), Colour(0xffff9f1c), Colour(0xffffe14d), Colour(0xff9bf65a), Colour(0xff35e6a8),
                                Colour(0xff33d6ff), Colour(0xff4d8bff), Colour(0xff8f6bff), Colour(0xffd86bff), Colour(0xffff6bc4)};
static const char* kNames[kModules] = {"Время", "Кач / Гейт", "Высота", "Форманты", "Гранулы", "Спектр", "Фильтр", "Перегруз", "Крашер", "Пространство"};
inline msx::Theme chronoTheme() { return {Colour(0xff07070f), Colour(0xff121325), Colour(0xffe8ecff), Colour(0xff6f7bff)}; }
enum Tool { Brush, Erase };

struct Dial : juce::Component {
    ChronoProcessor& proc; int selected = Pump, tool = Brush; float brush = 1; Patterns pat; int painting = -1;
    std::function<void(int)> onSelect;
    static constexpr float kOuter = 292, kWidth = 22.5f;
    explicit Dial(ChronoProcessor& p) : proc(p) { pat = p.patterns(); }
    juce::Point<float> centre() const { return getLocalBounds().toFloat().getCentre(); }
    static float outerOf(int m) { return kOuter - float(m) * kWidth; }
    int gridSize() const { static const int g[7] = {8, 12, 16, 18, 24, 32, 48}; return g[juce::jlimit(0, 6, int(proc.value(Grid) + 0.5f))]; }
    // the ring being drawn on takes the current grid
    void regrid(int m) {
        const int n = gridSize(), old = pat.len[size_t(m)];
        if (n == old) return;
        const auto from = pat.v[size_t(m)];
        for (int i = 0; i < n; ++i) pat.v[size_t(m)][size_t(i)] = from[size_t(i * old / n)];
        pat.len[size_t(m)] = n;
    }
    bool hit(juce::Point<float> p, int& ring, double& phase) const {
        const auto d = p - centre(); const float r = d.getDistanceFromOrigin();
        ring = int((kOuter - r) / kWidth);
        phase = std::atan2(d.x, -d.y) / (2 * kPi); if (phase < 0) phase += 1;
        return r <= kOuter && ring >= 0 && ring < kModules;
    }
    void paintAt(const juce::MouseEvent& e) {
        int ring; double phase; if (!hit(e.position, ring, phase)) return;
        if (painting < 0) return;
        const int len = pat.len[size_t(painting)]; float within;
        const int s = sectorAt(phase, len, proc.value(Swing), within);
        const float to = tool == Erase || e.mods.isRightButtonDown() ? 0.0f : brush;
        if (pat.v[size_t(painting)][size_t(s)] != to) { pat.v[size_t(painting)][size_t(s)] = to; proc.setPatterns(pat); }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        int ring; double phase; painting = -1;
        if (!hit(e.position, ring, phase)) return;
        painting = selected = ring;
        proc.undo.beginNewTransaction();
        pat = proc.patterns(); regrid(ring);
        if (proc.value(param(ring, On)) < 0.5f) if (auto* p = proc.state.getParameter(proc.spec.params[size_t(param(ring, On))].id)) p->setValueNotifyingHost(1);
        if (onSelect) onSelect(ring);
        paintAt(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override { paintAt(e); }
    void mouseUp(const juce::MouseEvent&) override { painting = -1; }
    void shapeRing(int shape) {                                            // stamps on the selected ring
        proc.undo.beginNewTransaction();
        pat = proc.patterns(); regrid(selected);
        const int n = pat.len[size_t(selected)], beat = juce::jmax(1, n / 4);
        juce::Random r;
        auto& v = pat.v[size_t(selected)];
        const int style = r.nextInt(4);
        for (int i = 0; i < n; ++i) {
            const float u = float(i % beat) / float(beat), t = float(i) / float(n);
            if (shape == 0) v[size_t(i)] = 1 - u;                                        // saw
            else if (shape == 1) v[size_t(i)] = 0.5f - 0.5f * std::cos(2 * float(kPi) * t * 2);   // sine
            else if (shape == 2) v[size_t(i)] = std::exp(-4 * u);                        // exp
            else if (shape == 3) v[size_t(i)] = t;                                       // rise
            else if (shape == 4) {                                                       // smart random: a fill at the end only
                if (t < 0.75f) v[size_t(i)] = 0;
                else v[size_t(i)] = style == 0 ? 1.0f : style == 1 ? float(i % 2) : style == 2 ? (r.nextFloat() < 0.6f ? 1.0f : 0.0f) : (t - 0.75f) * 4;
            } else v[size_t(i)] = 0;
        }
        proc.setPatterns(pat);
    }
    void update() { if (painting < 0) pat = proc.patterns(); repaint(); }
    void paint(juce::Graphics& g) override {
        const auto c = centre();
        g.setColour(Colour(0xff0b0c18)); g.fillEllipse(c.x - kOuter - 8, c.y - kOuter - 8, (kOuter + 8) * 2, (kOuter + 8) * 2);
        for (int i = 0; i < 96; ++i) {
            const float a = float(i) / 96 * juce::MathConstants<float>::twoPi;
            g.setColour(juce::Colours::white.withAlpha(i % 24 == 0 ? 0.8f : i % 6 == 0 ? 0.35f : 0.12f));
            g.drawLine({c.getPointOnCircumference(kOuter + 3, a), c.getPointOnCircumference(kOuter + (i % 24 == 0 ? 13.0f : 8.0f), a)}, i % 24 == 0 ? 2.0f : 1.0f);
        }
        const double now = proc.beat.load(); const float swing = proc.value(Swing);
        for (int m = 0; m < kModules; ++m) {
            const float r = outerOf(m) - kWidth * 0.5f, w = kWidth - 3.5f;
            const bool on = proc.value(param(m, On)) >= 0.5f;
            const int len = pat.len[size_t(m)];
            double phase = now / (4 * ringBars(int(proc.value(param(m, Speed)) + 0.5f))); phase -= std::floor(phase);
            float within; const int playing = sectorAt(phase, len, swing, within);
            const float glow = proc.glow[size_t(m)].load();
            for (int s = 0; s < len; ++s) {
                auto edge = [&](int k) { double x = k; if (swing > 0.001f && (k & 1) && k < len) x = k - 1 + 1 + 0.5 * swing; return float(x / len) * juce::MathConstants<float>::twoPi; };
                const float a0 = edge(s), a1 = edge(s + 1), gap = 1.2f / r;
                const float v = pat.v[size_t(m)][size_t(s)];
                juce::Path back; back.addCentredArc(c.x, c.y, r, r, 0, a0 + gap, a1 - gap, true);
                g.setColour(kRing[m].withAlpha(on ? (m == selected ? 0.16f : 0.08f) : 0.03f)); g.strokePath(back, juce::PathStrokeType(w));
                if (v <= 0) continue;
                const float lit = s == playing && on ? 1.0f : 0.0f;
                juce::Path fill; fill.addCentredArc(c.x, c.y, r - w * 0.5f * (1 - v), r - w * 0.5f * (1 - v), 0, a0 + gap, a1 - gap, true);
                if (lit > 0) { g.setColour(kRing[m].withAlpha(0.35f)); g.strokePath(fill, juce::PathStrokeType(w * v + 7)); }
                g.setColour((lit > 0 ? kRing[m].brighter(0.7f) : kRing[m]).withAlpha(on ? 0.9f : 0.2f)); g.strokePath(fill, juce::PathStrokeType(juce::jmax(2.0f, w * v)));
            }
            if (on) {                                                      // this ring's own hand
                const float a = float(phase) * juce::MathConstants<float>::twoPi;
                g.setColour(juce::Colours::white.withAlpha(0.6f + 0.4f * glow));
                g.drawLine({c.getPointOnCircumference(r - w * 0.5f - 1, a), c.getPointOnCircumference(r + w * 0.5f + 1, a)}, 2.4f);
            }
        }
        const float hub = outerOf(kModules) - 4;
        g.setColour(Colour(0xff10112a)); g.fillEllipse(c.x - hub, c.y - hub, hub * 2, hub * 2);
        g.setColour(kRing[selected].withAlpha(0.8f)); g.drawEllipse(c.x - hub, c.y - hub, hub * 2, hub * 2, 2);
        g.setColour(juce::Colours::white); g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
        g.drawText(msx::u8("ХРОНО"), juce::Rectangle<float>(hub * 2, 24).withCentre({c.x, c.y - 10}), juce::Justification::centred);
        g.setColour(kRing[selected]); g.setFont(12.0f);
        g.drawText(msx::u8(kNames[selected]), juce::Rectangle<float>(hub * 2, 16).withCentre({c.x, c.y + 12}), juce::Justification::centred);
    }
};

struct Page : msx::Page {
    ChronoProcessor& cp; Dial dial;
    std::array<std::vector<juce::Component*>, kModules> shown;
    std::array<juce::TextButton*, kModules> names {}, ups {}, downs {};
    juce::TextButton* brushButton = nullptr; juce::TextButton* eraseButton = nullptr;
    juce::Slider strength { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    static constexpr int kW = 1200, kH = 780;
    explicit Page(ChronoProcessor& p) : msx::Page(p, chronoTheme(), kW, kH), cp(p), dial(p) {
        addAndMakeVisible(dial); dial.setBounds(270, 70, 620, 620);
        dial.onSelect = [this](int m) { select(m); };
        for (int m = 0; m < kModules; ++m) {
            control(param(m, On), {18, 0, 28, 30}, kRing[m]); toggles.getLast()->setButtonText({});
            names[size_t(m)] = button(msx::u8(kNames[m]), {50, 0, 130, 30}, [this, m] { select(m); });
            ups[size_t(m)] = button(msx::u8("▲"), {184, 0, 28, 30}, [this, m] { move(m, -1); });
            downs[size_t(m)] = button(msx::u8("▼"), {214, 0, 28, 30}, [this, m] { move(m, 1); });
            moduleToggles[size_t(m)] = toggles.getLast();
            // each module's own controls, shown when it is selected
            control(param(m, Speed), {930, 128, 240, 30}, kRing[m]); shown[size_t(m)].push_back(combos.getLast());
            control(param(m, Mode), {930, 190, 240, 30}, kRing[m]); shown[size_t(m)].push_back(combos.getLast());
            control(param(m, Amount), {930, 240, 116, 124}, kRing[m]); shown[size_t(m)].push_back(knobs.getLast());
            control(param(m, Tone), {1054, 240, 116, 124}, kRing[m]); shown[size_t(m)].push_back(knobs.getLast());
        }
        brushButton = button(msx::u8("Кисть"), {930, 412, 116, 32}, [this] { dial.tool = Brush; });
        eraseButton = button(msx::u8("Ластик"), {1054, 412, 116, 32}, [this] { dial.tool = Erase; });
        addAndMakeVisible(strength); strength.setBounds(930, 462, 240, 26); strength.setRange(0.1, 1, 0.1); strength.setValue(1, juce::dontSendNotification);
        strength.onValueChange = [this] { dial.brush = float(strength.getValue()); };
        const char* shapes[6] = {"Пила", "Синус", "Экспонента", "Подъём", "Умный рандом", "Очистить"};
        for (int i = 0; i < 6; ++i) button(msx::u8(shapes[i]), {930 + (i % 2) * 124, 500 + (i / 2) * 38, 116, 32}, [this, i] { dial.shapeRing(i); });
        control(Grid, {930, 646, 240, 30}, chronoTheme().accent);
        const int ids[6] = {Intensity, Swing, Mix, Attack, Release, Output};
        const int xs[6] = {20, 130, 300, 410, 960, 1070};
        for (int i = 0; i < 6; ++i) control(ids[i], {xs[i], 686, 100, 90}, i < 2 ? Colour(0xff6f7bff) : Colour(0xff33d6ff));
        layoutList(); select(Pump);
        browser.toFront(false); about.toFront(false);
    }
    std::array<juce::ToggleButton*, kModules> moduleToggles {};
    void layoutList() {                                                  // the list follows the processing order
        const auto order = cp.patterns().order;
        for (int k = 0; k < kModules; ++k) {
            const int m = order[size_t(k)], y = 96 + k * 55;
            moduleToggles[size_t(m)]->setTopLeftPosition(18, y); names[size_t(m)]->setTopLeftPosition(50, y);
            ups[size_t(m)]->setTopLeftPosition(184, y); downs[size_t(m)]->setTopLeftPosition(214, y);
        }
    }
    void move(int m, int delta) {
        auto pat = cp.patterns(); int at = 0;
        for (int k = 0; k < kModules; ++k) if (pat.order[size_t(k)] == m) at = k;
        const int to = at + delta; if (to < 0 || to >= kModules) return;
        std::swap(pat.order[size_t(at)], pat.order[size_t(to)]);
        proc.undo.beginNewTransaction(); cp.setPatterns(pat); layoutList(); repaint();
    }
    void select(int m) {
        dial.selected = m;
        for (int k = 0; k < kModules; ++k) { for (auto* c : shown[size_t(k)]) c->setVisible(k == m); names[size_t(k)]->setToggleState(k == m, juce::dontSendNotification); }
        repaint();
    }
    juce::String lastRings;
    void tick() override {
        msx::Page::tick(); cp.sync();
        if (cp.extra() != lastRings) { lastRings = cp.extra(); layoutList(); }
        brushButton->setToggleState(dial.tool == Brush, juce::dontSendNotification); eraseButton->setToggleState(dial.tool == Erase, juce::dontSendNotification);
        dial.update();
    }
    void paint(juce::Graphics& g) override {
        g.setGradientFill({Colour(0xff17163a), 580, 380, Colour(0xff04040a), 0, 0, true}); g.fillAll();
        paintBar(g);
        auto panel = [&](juce::Rectangle<float> r) { g.setColour(Colour(0x90121325)); g.fillRoundedRectangle(r, 14); g.setColour(Colour(0x406f7bff)); g.drawRoundedRectangle(r, 14, 1.2f); };
        panel({10, 44, 242, 632}); panel({918, 44, 272, 640});
        g.setColour(chronoTheme().text); g.setFont(juce::Font(juce::FontOptions(24.0f, juce::Font::bold)));
        g.drawText("ChronoFill FX", 22, 50, 220, 30, juce::Justification::centredLeft);
        g.setColour(chronoTheme().text.withAlpha(0.5f)); g.setFont(11.0f);
        g.drawText(msx::u8("цепочка: сверху вниз"), 22, 76, 220, 14, juce::Justification::centredLeft);
        const auto order = cp.patterns().order;
        for (int k = 0; k < kModules; ++k) { const int m = order[size_t(k)]; g.setColour(kRing[m].withAlpha(0.35f + 0.65f * cp.glow[size_t(m)].load())); g.fillRoundedRectangle(12.0f, float(96 + k * 55), 4, 30, 2); }
        g.setColour(kRing[dial.selected]); g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
        g.drawText(msx::u8(kNames[dial.selected]), 930, 56, 240, 30, juce::Justification::centredLeft);
        g.setColour(chronoTheme().text.withAlpha(0.6f)); g.setFont(11.0f);
        g.drawText(msx::u8("СКОРОСТЬ КОЛЬЦА"), 932, 110, 240, 14, juce::Justification::centredLeft);
        g.drawText(msx::u8("РЕЖИМ"), 932, 172, 240, 14, juce::Justification::centredLeft);
        g.drawText(msx::u8("РИСОВАНИЕ"), 932, 392, 240, 14, juce::Justification::centredLeft);
        g.drawText(msx::u8("СЕКТОРОВ НА КРУГЕ"), 932, 628, 240, 14, juce::Justification::centredLeft);
        g.drawText(msx::u8("Тяни по кольцу, чтобы закрасить · правая кнопка стирает"), 270, 700, 620, 16, juce::Justification::centred);
    }
};
}

juce::AudioProcessorEditor* ChronoProcessor::createEditor() {
    return new msx::Editor(*this, ui::chronoTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChronoProcessor(); }
