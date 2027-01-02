// MSX CRT Vocal Rack - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "Presets.h"

inline const msx::Spec& voxSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "CRT Vocal Rack", false, {}, {"Чистый голос", "Рэп и Речитатив", "Поп и Мелодик", "Автотюн", "Атмосфера", "Эффекты"}, {} };
        for (auto& p : vrack::params()) s.params.push_back({p.id, p.name, p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : vrack::factory()) s.factory.push_back({p.category, p.name, p.set, p.order});
        return s;
    }();
    return spec;
}

class VoxProcessor : public msx::Processor, private juce::Timer {
public:
    enum Scan { Idle, Wanted, Running, Done };
    std::atomic<int> listening { Idle };
    std::atomic<float> scanned { 0 }, hz { 0 }, note { 0 }, target { 0 }, corr { 0 }, inPeak { 0 }, outPeak { 0 }, gr { 0 }, ess { 0 }, gate { 1 }, lufs { -70 }, duck { 0 };
    std::atomic<double> bpm { 120 };
    juce::String scanText { msx::u8("Нажми и пой 5 секунд обычным голосом") };
    int tape = -1;

    VoxProcessor() : msx::Processor(voxSpec()) {
        applyExtra(vrack::factory()[0].order); apply(valuesFor(spec.factory[0])); undo.clearUndoHistory(); startTimerHz(10);
    }
    ~VoxProcessor() override { stopTimer(); }

    // ---- pedal order lives in the parameter tree, so projects, presets and Undo keep it
    juce::String extra() const override { return state.state.getProperty("order", "012345").toString(); }
    void applyExtra(const juce::String& s) override {
        const auto o = vrack::Order::parse(s.toStdString());
        state.state.setProperty("order", juce::String(o.text()), &undo); sync();
    }
    vrack::Order order() const { return vrack::Order::parse(extra().toStdString()); }
    void sync() { int packed = 0; const auto o = order(); for (int i = vrack::kPedals - 1; i >= 0; --i) packed = packed * 8 + o.p[size_t(i)]; packedOrder = packed; }
    void movePedal(int pedal, int slot) {
        auto o = order(); std::vector<int> list(o.p.begin(), o.p.end());
        list.erase(std::find(list.begin(), list.end(), pedal)); list.insert(list.begin() + juce::jlimit(0, vrack::kPedals - 1, slot), pedal);
        std::copy(list.begin(), list.end(), o.p.begin()); undo.beginNewTransaction(); applyExtra(juce::String(o.text()));
    }

    // ---- four cassettes: whole snapshots saved with the project
    juce::String tapeData(int i) const { return state.state.getProperty("tape" + juce::String(i), juce::String()).toString(); }
    void record(int i) {
        juce::StringArray values; for (float v : current()) values.add(juce::String(v, 3));
        state.state.setProperty("tape" + juce::String(i), values.joinIntoString(",") + ";" + extra(), &undo); tape = i;
    }
    void play(int i) {
        const auto data = tapeData(i); if (data.isEmpty()) { record(i); return; }
        const auto values = juce::StringArray::fromTokens(data.upToFirstOccurrenceOf(";", false, false), ",", "");
        auto v = current(); for (int k = 0; k < juce::jmin(values.size(), int(v.size())); ++k) v[size_t(k)] = values[k].getFloatValue();
        undo.beginNewTransaction(); apply(v); applyExtra(data.fromFirstOccurrenceOf(";", false, false)); tape = i;
    }

    void startScan() { scanText = msx::u8("Пой... (в FL запись или воспроизведение должны идти)"); listening = Wanted; }
    void finishScan() {
        if (listening.load() != Done) return;
        const auto r = calibrator.result(); listening = Idle;
        if (!r.ok) { scanText = msx::u8("Голос не услышан. Проверь сигнал и попробуй ещё раз"); return; }
        undo.beginNewTransaction();
        auto v = current();
        auto put = [&](int i, float x) { v[size_t(i)] = x; };
        using namespace vrack;
        put(MudHz, r.mudHz); put(EssHz, r.essHz);
        put(param(Clean, On), 1); put(param(Clean, A), r.gate); put(param(Clean, B), r.lowCut);
        put(param(Comp, On), 1); put(param(Comp, A), r.thr); put(param(Comp, B), r.ratio);
        apply(v);
        scanText = msx::u8("Готово: голос ~") + juce::String(juce::roundToInt(r.f0)) + msx::u8(" Гц, шум ") + juce::String(juce::roundToInt(r.noise))
                 + msx::u8(" дБ, коробка ") + juce::String(juce::roundToInt(r.mudHz)) + msx::u8(" Гц, свист ") + juce::String(r.essHz / 1000, 1) + msx::u8(" кГц");
    }

    vrack::Values values() const { vrack::Values v; for (int i = 0; i < vrack::kNumParams; ++i) v[size_t(i)] = value(i); return v; }
    vrack::Order liveOrder() const { vrack::Order o; int p = packedOrder; for (int i = 0; i < vrack::kPedals; ++i) { o.p[size_t(i)] = p % 8; p /= 8; } return o; }
    void prepareToPlay(double rate, int) override {
        engine.set(values(), liveOrder()); engine.prepare(rate, highQuality()); setLatencySamples(engine.latency());
        calibrator.start(rate); sampleRate = rate;
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2 || total == 0) return;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) if (auto b = pos->getBpm()) bpm = *b;
        float* l = buffer.getWritePointer(0); float* r = buffer.getWritePointer(1);
        inPeak = juce::jmax(inPeak.load(), buffer.getMagnitude(0, total));
        if (listening.load() == Wanted) { calibrator.start(sampleRate); listening = Running; }
        if (listening.load() == Running) {
            for (int i = 0; i < total; ++i) if (calibrator.push(0.5f * (l[i] + r[i]))) { listening = Done; break; }
            scanned = calibrator.progress();
        }
        engine.set(values(), liveOrder());
        engine.process(l, r, total, bpm.load());
        const auto& m = engine.meters;
        hz = m.hz; note = m.note; target = m.target; corr = m.corr; gr = m.comp; ess = m.ess; gate = m.gate; lufs = m.lufs; duck = m.duck;
        outPeak = juce::jmax(outPeak.load(), m.peak);
    }
    void setStateInformation(const void* data, int size) override { msx::Processor::setStateInformation(data, size); sync(); }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void timerCallback() override { finishScan(); sync(); }   // sync: Undo changes the order behind our back
    vrack::Engine engine; vrack::Calibrator calibrator; std::atomic<int> packedOrder { 0 }; double sampleRate = 48000;
};

namespace ui {
using juce::Colour;
using namespace vrack;
const Colour kGreen(0xff5cf2a0), kAmber(0xffffb347), kPink(0xffff5c8a), kCyan(0xff53d8ff), kViolet(0xffb48bff), kYellow(0xffffe066);
const Colour kPedal[kPedals] = {Colour(0xff2f6f62), Colour(0xff8a5a24), Colour(0xff8a2f55), Colour(0xff8c3a2a), Colour(0xff2e5b8c), Colour(0xff55408c)};
const Colour kGlow[kPedals] = {kGreen, kAmber, kPink, Colour(0xffff8a5c), kCyan, kViolet};
static const char* kPedalName[kPedals] = {"CLEAN", "COMP", "AUTO-TUNE", "TONE", "DOUBLE", "SPACE"};
inline msx::Theme voxTheme() { return {Colour(0xff120f14), Colour(0xff1d1822), Colour(0xfff1e9dc), Colour(0xffffb347)}; }
inline juce::Font mono(float size, bool bold = false) { return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain)); }
inline juce::String noteName(float midi) {
    static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int m = juce::roundToInt(midi); return juce::String(n[((m % 12) + 12) % 12]) + juce::String(m / 12 - 1);
}

// one television: only these repaint while audio runs
struct Screen : juce::Component {
    static constexpr int kPoints = 150;
    VoxProcessor& proc; int kind;
    std::array<float, kPoints> a {}, b {};
    Screen(VoxProcessor& p, int k) : proc(p), kind(k) { setOpaque(true); setInterceptsMouseClicks(false, false); }
    void update() {
        std::rotate(a.begin(), a.begin() + 1, a.end()); std::rotate(b.begin(), b.begin() + 1, b.end());
        if (kind == 0) { const float n = proc.note, t = proc.target; a.back() = n; b.back() = n > 0 ? n + proc.corr + (t > 0 ? t - std::round(n + proc.corr) : 0.0f) : 0; }
        if (kind == 1) { a.back() = proc.inPeak.exchange(0); b.back() = proc.outPeak.exchange(0); }
        repaint();
    }
    void trace(juce::Graphics& g, const std::array<float, kPoints>& v, juce::Rectangle<float> r, float lo, float hi, Colour c, bool gaps) {
        juce::Path p; bool on = false;
        for (int i = 0; i < kPoints; ++i) {
            if (gaps && v[size_t(i)] <= 0) { on = false; continue; }
            const float x = r.getX() + r.getWidth() * i / (kPoints - 1), y = r.getBottom() - r.getHeight() * juce::jlimit(0.0f, 1.0f, (v[size_t(i)] - lo) / (hi - lo));
            if (on) p.lineTo(x, y); else p.startNewSubPath(x, y);
            on = true;
        }
        g.setColour(c.withAlpha(0.22f)); g.strokePath(p, juce::PathStrokeType(5.0f)); g.setColour(c); g.strokePath(p, juce::PathStrokeType(1.6f));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(Colour(0xff050807));
        const auto r = getLocalBounds().toFloat().reduced(12, 10);
        g.setFont(mono(11, true));
        if (kind == 0) {
            g.setColour(kPink); g.drawText(msx::u8("ТВ 1 · ПИТЧ"), r.toNearestInt().removeFromTop(14), juce::Justification::left);
            const float n = proc.note, t = proc.target;
            g.setFont(mono(44, true)); g.setColour(kGreen); g.drawText(t > 0 ? noteName(t) : juce::String("--"), r.toNearestInt().removeFromTop(64).withTrimmedTop(14), juce::Justification::left);
            g.setFont(mono(12)); g.setColour(kGreen.withAlpha(0.7f));
            if (n > 0) g.drawText(msx::u8("пою ") + noteName(n) + "  " + juce::String(juce::roundToInt(proc.hz.load())) + msx::u8(" Гц"), r.toNearestInt().removeFromTop(40).withTrimmedTop(20), juce::Justification::right);
            float mid = 0; int count = 0; for (float v : a) if (v > 0) { mid += v; ++count; }
            mid = count ? mid / count : 57;
            const auto area = r.withTrimmedTop(66);
            g.setColour(kGreen.withAlpha(0.1f)); for (int s = -6; s <= 6; ++s) g.drawHorizontalLine(int(area.getCentreY() - area.getHeight() * s / 14), area.getX(), area.getRight());
            trace(g, a, area, mid - 7, mid + 7, kPink.withAlpha(0.65f), true); trace(g, b, area, mid - 7, mid + 7, kGreen, true);
        } else if (kind == 1) {
            g.setColour(kCyan); g.drawText(msx::u8("ТВ 2 · ВОЛНА И ЧИСТКА"), r.toNearestInt().removeFromTop(14), juce::Justification::left);
            const auto area = r.withTrimmedTop(20).withTrimmedBottom(38);
            const float mid = area.getCentreY();
            for (int i = 0; i < kPoints; ++i) {
                const float x = area.getX() + area.getWidth() * i / kPoints, in = std::sqrt(juce::jmin(1.0f, a[size_t(i)])), out = std::sqrt(juce::jmin(1.0f, b[size_t(i)]));
                g.setColour(kCyan.withAlpha(0.28f)); g.drawVerticalLine(int(x), mid - in * area.getHeight() / 2, mid + in * area.getHeight() / 2 + 1);
                g.setColour(kCyan); g.fillRect(x, mid - out * area.getHeight() / 2, 1.5f, 2.0f); g.fillRect(x, mid + out * area.getHeight() / 2, 1.5f, 2.0f);
            }
            const char* names[3] = {"DE-ESS", "КОМП", "ГЕЙТ"};
            const float amount[3] = {proc.ess / 15, proc.gr / 18, 1 - proc.gate};
            const Colour colour[3] = {kYellow, kAmber, kPink};
            for (int i = 0; i < 3; ++i) {
                const float x = r.getX() + i * r.getWidth() / 3, w = r.getWidth() / 3 - 10;
                g.setFont(mono(10)); g.setColour(colour[i].withAlpha(0.8f)); g.drawText(msx::u8(names[i]), int(x), int(r.getBottom()) - 26, int(w), 12, juce::Justification::left);
                g.setColour(colour[i].withAlpha(0.18f)); g.fillRect(x, r.getBottom() - 10, w, 6.0f);
                g.setColour(colour[i]); g.fillRect(x, r.getBottom() - 10, w * juce::jlimit(0.0f, 1.0f, amount[i]), 6.0f);
            }
        } else {
            g.setColour(kAmber); g.drawText(msx::u8("ТВ 3 · УРОВНИ"), r.toNearestInt().removeFromTop(14), juce::Justification::left);
            const float l = proc.lufs;
            const juce::String rows[4][2] = {{"LUFS", l > -60 ? juce::String(l, 1) : juce::String("--")}, {"COMP dB", juce::String(-proc.gr.load(), 1)},
                                             {"BPM", juce::String(juce::roundToInt(proc.bpm.load()))}, {msx::u8("ДАКИНГ %"), juce::String(juce::roundToInt(proc.duck.load() * 100))}};
            for (int i = 0; i < 4; ++i) {
                const int y = int(r.getY()) + 28 + i * 48;
                g.setFont(mono(13)); g.setColour(kAmber.withAlpha(0.65f)); g.drawText(rows[i][0], int(r.getX()), y, 110, 36, juce::Justification::left);
                g.setFont(mono(34, true)); g.setColour(kAmber); g.drawText(rows[i][1], int(r.getX()) + 90, y, int(r.getWidth()) - 90, 36, juce::Justification::right);
            }
        }
        g.setColour(juce::Colours::black.withAlpha(0.28f)); for (int y = 0; y < getHeight(); y += 3) g.fillRect(0, y, getWidth(), 1);
    }
};

struct Cassette : juce::Component, juce::SettableTooltipClient {
    VoxProcessor& proc; int index;
    Cassette(VoxProcessor& p, int i) : proc(p), index(i) { setTooltip(msx::u8("Клик: включить (пустая — записать). Правый клик: перезаписать")); }
    void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() || e.mods.isShiftDown()) proc.record(index); else proc.play(index); }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(2);
        const bool full = proc.tapeData(index).isNotEmpty(), on = proc.tape == index;
        g.setColour(full ? Colour(0xff3a3140) : Colour(0xff231e28)); g.fillRoundedRectangle(r, 6);
        g.setColour(on ? kAmber : Colour(0xff6a5f70)); g.drawRoundedRectangle(r, 6, on ? 2.5f : 1.0f);
        g.setColour(full ? kPedal[size_t(index + 1)].brighter(0.4f) : Colour(0xff4a4250)); g.fillRoundedRectangle(r.getX() + 8, r.getY() + 7, r.getWidth() - 16, 18, 3);
        g.setColour(Colour(0xfff1e9dc)); g.setFont(mono(13, true)); g.drawText(juce::String::charToString(juce::juce_wchar('A' + index)), getLocalBounds().withHeight(32), juce::Justification::centred);
        g.setColour(Colour(0xff0d0b10));
        for (float x : {r.getX() + r.getWidth() * 0.3f, r.getX() + r.getWidth() * 0.7f}) { g.fillEllipse(x - 7, r.getBottom() - 22, 14, 14); }
        if (!full) { g.setColour(Colour(0xff8a8090)); g.setFont(10.0f); g.drawText(msx::u8("пусто"), getLocalBounds().withTrimmedTop(30), juce::Justification::centred); }
    }
};

struct PedalBox : juce::Component {
    VoxProcessor& proc; int pedal;
    juce::OwnedArray<msx::Knob> knobs; juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboLinks;
    juce::TextButton foot;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> footLink;
    juce::ComponentDragger dragger; bool dragging = false;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> labels;
    std::function<void()> dropped;
    PedalBox(VoxProcessor& p, int n, juce::Component* popups) : proc(p), pedal(n) {
        setSize(190, 326);
        for (int i = 0; i < 4; ++i) place(param(pedal, A + i), {4 + (i % 2) * 92, 44 + (i / 2) * 88, 90, 82}, popups);
        place(param(pedal, Mix), {4, 232, 90, 84}, popups);
        addAndMakeVisible(foot); foot.setBounds(106, 250, 70, 56); foot.setClickingTogglesState(true);
        footLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state, p.spec.params[size_t(param(pedal, On))].id, foot);
        foot.onStateChange = [this] { foot.setButtonText(foot.getToggleState() ? "ON" : "OFF"); repaint(); };
        foot.onStateChange();
    }
    void place(int index, juce::Rectangle<int> r, juce::Component* popups) {
        const auto& info = proc.spec.params[size_t(index)];
        if (info.choices == nullptr) {
            auto* k = knobs.add(new msx::Knob(proc, index, popups)); addAndMakeVisible(k); k->setBounds(r);
            k->slider.setColour(juce::Slider::rotarySliderFillColourId, kGlow[pedal]);
        } else {
            auto* x = combos.add(new juce::ComboBox()); addAndMakeVisible(x); x->setBounds(r.getX() + 2, r.getY() + 22, r.getWidth() - 4, 28);
            x->addItemList(juce::StringArray::fromTokens(msx::u8(info.choices), "|", ""), 1);
            comboLinks.add(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(proc.state, info.id, *x));
            labels.push_back({msx::u8(info.name), r.withTrimmedTop(r.getHeight() - 16)});
        }
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(1);
        const bool on = foot.getToggleState();
        g.setColour(on ? kPedal[pedal] : kPedal[pedal].withMultipliedSaturation(0.3f).darker(0.5f)); g.fillRoundedRectangle(r, 12);
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillRoundedRectangle(r.reduced(5).withTrimmedTop(32), 8);
        g.setColour(juce::Colours::white.withAlpha(0.22f)); g.drawRoundedRectangle(r, 12, 1.4f);
        g.setColour(juce::Colour(0xfff6f1e7)); g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold))); g.drawText(kPedalName[pedal], 12, 7, getWidth() - 40, 24, juce::Justification::centredLeft);
        g.setColour(on ? kGlow[pedal] : juce::Colour(0xff3a343f)); g.fillEllipse(getWidth() - 24.0f, 13, 11, 11);
        if (on) { g.setColour(kGlow[pedal].withAlpha(0.3f)); g.fillEllipse(getWidth() - 28.0f, 9, 19, 19); }
        g.setColour(juce::Colour(0xfff1e9dc)); g.setFont(12.0f); for (auto& l : labels) g.drawText(l.first, l.second, juce::Justification::centred);
    }
    void mouseDown(const juce::MouseEvent& e) override { dragging = e.y < 38; if (dragging) { toFront(false); dragger.startDraggingComponent(this, e); } }
    void mouseDrag(const juce::MouseEvent& e) override { if (dragging) dragger.dragComponent(this, e, nullptr); }
    void mouseUp(const juce::MouseEvent&) override { if (dragging && dropped) dropped(); dragging = false; }
    void mouseMove(const juce::MouseEvent& e) override { setMouseCursor(e.y < 38 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
};

struct Page : msx::Page {
    VoxProcessor& vp;
    std::array<std::unique_ptr<Screen>, 3> screens;
    std::array<std::unique_ptr<Cassette>, 4> tapes;
    std::array<std::unique_ptr<PedalBox>, kPedals> pedals;
    juce::Image backdrop; juce::TextButton* scanButton = nullptr;
    juce::String shownOrder, shownText; int shownTape = -2;
    static constexpr int kW = 1200, kH = 760;
    static juce::Rectangle<int> tv(int i) { return {14 + i * 394, 40, 384, 262}; }
    explicit Page(VoxProcessor& p) : msx::Page(p, voxTheme(), kW, kH), vp(p) {
        setOpaque(true);
        for (int i = 0; i < 3; ++i) { screens[size_t(i)] = std::make_unique<Screen>(p, i); addAndMakeVisible(*screens[size_t(i)]); screens[size_t(i)]->setBounds(tv(i).reduced(16).withTrimmedBottom(8)); }
        scanButton = button(msx::u8("СКАНИРОВАТЬ ГОЛОС"), {22, 318, 220, 44}, [this] { vp.startScan(); });
        control(Aggro, {524, 312, 140, 104}, kPink); control(Energy, {690, 312, 140, 104}, kAmber); control(Punch, {856, 312, 140, 104}, kCyan);
        control(Output, {1090, 318, 92, 92}, Colour(0xfff1e9dc));
        for (int i = 0; i < 4; ++i) { tapes[size_t(i)] = std::make_unique<Cassette>(p, i); addAndMakeVisible(*tapes[size_t(i)]); tapes[size_t(i)]->setBounds(262 + i * 62, 320, 58, 62); }
        for (int i = 0; i < kPedals; ++i) {
            auto& box = pedals[size_t(i)]; box = std::make_unique<PedalBox>(p, i, this); addAndMakeVisible(*box);
            box->dropped = [this, i] { vp.movePedal(i, juce::jlimit(0, kPedals - 1, (pedals[size_t(i)]->getBounds().getCentreX() - 14) / 196)); shownOrder = {}; arrange(); };
        }
        drawBackdrop(); arrange();
        browser.toFront(false); about.toFront(false);
    }
    void arrange() {
        if (shownOrder == vp.extra()) return;
        shownOrder = vp.extra(); const auto o = vp.order();
        for (int slot = 0; slot < kPedals; ++slot) pedals[size_t(o.p[size_t(slot)])]->setTopLeftPosition(14 + slot * 196, 419);
    }
    // the room never moves, so it is drawn once; Documents/Mastex/CRTVocalRack.png replaces it
    void drawBackdrop() {
        backdrop = juce::Image(juce::Image::RGB, kW, kH, true);
        juce::Graphics g(backdrop);
        g.setGradientFill(juce::ColourGradient(Colour(0xff1c1520), 0, 0, Colour(0xff0b090d), 0, float(kH), false)); g.fillAll();
        const auto own = juce::ImageFileFormat::loadFrom(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Mastex/CRTVocalRack.png"));
        if (own.isValid()) { g.drawImage(own, juce::Rectangle<float>(0, 0, kW, kH), juce::RectanglePlacement::fillDestination); g.setColour(juce::Colours::black.withAlpha(0.25f)); g.fillAll(); }
        g.setColour(Colour(0xff3b2a20)); g.fillRect(8, 386, 502, 8); g.setColour(Colour(0xff24190f)); g.fillRect(8, 394, 502, 4);
        g.setColour(Colour(0xff6a5f70)); g.setFont(11.0f); g.drawText(msx::u8("КАССЕТЫ: 4 варианта для сравнения"), 262, 304, 250, 14, juce::Justification::left);
        g.setColour(Colour(0x22ffffff)); g.fillRoundedRectangle(514, 308, 492, 110, 10);
        for (int i = 0; i < 3; ++i) {
            const auto r = tv(i).toFloat();
            g.setColour(Colour(0xff4a3b32)); g.fillRoundedRectangle(r, 18); g.setColour(Colour(0xff6b574a)); g.drawRoundedRectangle(r.reduced(1), 18, 2);
            g.setColour(Colour(0xff16100d)); g.fillRoundedRectangle(r.reduced(9).withTrimmedBottom(8), 14);
            g.setColour(Colour(0xff2a201a)); g.fillEllipse(r.getRight() - 30, r.getBottom() - 13, 8, 8); g.fillEllipse(r.getRight() - 46, r.getBottom() - 13, 8, 8);
        }
        g.setColour(Colour(0xff6a5f70)); g.setFont(11.0f); g.drawText(msx::u8("ПЕДАЛИ: тяни за название, чтобы поменять порядок. Сигнал идёт слева направо"), 14, 747, 700, 12, juce::Justification::left);
    }
    void tick() override {
        msx::Page::tick(); arrange();
        for (auto& s : screens) s->update();
        const bool scanning = vp.listening.load() != VoxProcessor::Idle;
        scanButton->setButtonText(scanning ? msx::u8("СЛУШАЮ... ") + juce::String(juce::roundToInt(vp.scanned.load() * 100)) + "%" : msx::u8("СКАНИРОВАТЬ ГОЛОС"));
        if (shownText != vp.scanText) { shownText = vp.scanText; repaint(20, 364, 240, 22); }
        if (shownTape != vp.tape) { shownTape = vp.tape; for (auto& t : tapes) t->repaint(); }
    }
    void paint(juce::Graphics& g) override {
        g.drawImageAt(backdrop, 0, 0); paintBar(g);
        g.setColour(Colour(0xffbfb4c4)); g.setFont(11.0f); g.drawFittedText(vp.scanText, 22, 364, 232, 22, juce::Justification::topLeft, 2);
    }
};
}

juce::AudioProcessorEditor* VoxProcessor::createEditor() {
    return new msx::Editor(*this, ui::voxTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VoxProcessor(); }
