#include <juce_audio_utils/juce_audio_utils.h>
#include "Presets.h"

using Apvts = juce::AudioProcessorValueTreeState;
using desmo::kEnvPoints;

static Apvts::ParameterLayout layout() {
    Apvts::ParameterLayout l;
    auto add = [&](const char* id, const char* name, float lo, float hi, float def) {
        const juce::String key(id);
        if (key == "mode" || key == "distType" || key == "oversample") {
            const juce::StringArray items = key == "mode" ? juce::StringArray{"Low-pass", "Band-pass", "High-pass"}
                : key == "distType" ? juce::StringArray{"Distortion", "Wavefolder", "Bitcrusher"} : juce::StringArray{"Oversampling x2", "Oversampling x4"};
            l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{key, 1}, name, items, int(def)));
        } else
            l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{key, 1}, name, lo, hi, def));
    };
#define X(id, name, lo, hi, def) add(#id, name, float(lo), float(hi), float(def));
    DESMO_PARAMS(X)
#undef X
    return l;
}

class DesmoProcessor : public juce::AudioProcessor, private juce::Thread {
public:
    DesmoProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), Thread("wavetable") {
        for (auto& v : drawn) v = 1.0f;
        loadPreset(0);
        startThread();
    }
    ~DesmoProcessor() override { stopThread(4000); }

    Apvts state{*this, nullptr, "DesmoSynth", layout()};
    juce::MidiKeyboardState keyboard;
    std::array<std::atomic<float>, kEnvPoints> drawn;
    std::array<std::atomic<float>, 2048> scope{};
    std::atomic<int> scopePos{0};
    std::atomic<float> phase{-1.0f};

    desmo::Params readParams() const {
        desmo::Params p;
#define X(id, name, lo, hi, def) p.id = state.getRawParameterValue(#id)->load();
        DESMO_PARAMS(X)
#undef X
        return p;
    }
    juce::String getFormula() const { const juce::ScopedLock sl(buildLock); return formula; }
    std::shared_ptr<const desmo::Wavetable> displayTable() const { const juce::SpinLock::ScopedLockType sl(tableLock); return pending; }

    // Returns an empty string on success; otherwise the old sound stays.
    juce::String setFormula(const juce::String& text) {
        const juce::ScopedLock sl(buildLock);
        std::string error;
        const auto macro = desmo::macroOf(readParams());
        auto table = desmo::buildWavetable(text.toStdString(), macro, error);
        if (!table) return error;
        formula = text; built = macro; publish(table);
        return {};
    }
    void rebuildIfNeeded() {
        const juce::ScopedLock sl(buildLock);
        const auto m = desmo::macroOf(readParams());
        if (m.a == built.a && m.b == built.b && m.c == built.c && m.d == built.d && m.env == built.env) return;
        built = m;
        std::string error;
        if (auto table = desmo::buildWavetable(formula.toStdString(), m, error)) publish(table);
    }
    void loadPreset(int index) {
        const auto& pre = desmo::factoryPresets()[size_t(index)];
        for (auto* param : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(param)) r->setValueNotifyingHost(r->getDefaultValue());
        for (const auto& kv : pre.values)
            if (auto* r = state.getParameter(kv.first)) r->setValueNotifyingHost(r->convertTo0to1(kv.second));
        for (auto& v : drawn) v = 1.0f;
        setFormula(pre.formula);
        preset = index;
    }
    std::unique_ptr<juce::XmlElement> toXml() {
        auto tree = state.copyState();
        juce::StringArray points; for (auto& v : drawn) points.add(juce::String(v.load(), 3));
        tree.setProperty("formula", getFormula(), nullptr);
        tree.setProperty("envelope", points.joinIntoString(" "), nullptr);
        return tree.createXml();
    }
    bool fromXml(const juce::XmlElement& xml) {
        if (!xml.hasTagName("DesmoSynth")) return false;
        const auto tree = juce::ValueTree::fromXml(xml);
        state.replaceState(tree);
        const auto points = juce::StringArray::fromTokens(tree.getProperty("envelope").toString(), " ", "");
        for (int i = 0; i < kEnvPoints; ++i) drawn[size_t(i)] = i < points.size() ? juce::jlimit(0.0f, 1.0f, points[i].getFloatValue()) : 1.0f;
        setFormula(tree.getProperty("formula").toString());
        preset = -1;
        return true;
    }
    int preset = 0;

    void prepareToPlay(double sampleRate, int) override { engine.prepare(sampleRate); }
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = audio.getNumSamples();
        audio.clear();
        keyboard.processNextMidiBuffer(midi, 0, total, true);
        if (isNonRealtime()) rebuildIfNeeded();                 // automation stays exact while exporting
        { const juce::SpinLock::ScopedTryLockType sl(tableLock); if (sl.isLocked()) engine.setTable(pending); }
        engine.setParams(readParams());
        for (int i = 0; i < kEnvPoints; ++i) engine.drawn[size_t(i)] = drawn[size_t(i)].load();

        auto* left = audio.getWritePointer(0);
        auto* right = audio.getWritePointer(1);
        int done = 0;
        auto renderTo = [&](int end) { if (end > done) { engine.process(left + done, right + done, end - done); done = end; } };
        for (const auto event : midi) {
            renderTo(juce::jlimit(0, total, event.samplePosition));
            const auto m = event.getMessage();
            if (m.isNoteOn()) engine.noteOn(m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff()) engine.noteOff(m.getNoteNumber());
            else if (m.isSustainPedalOn()) engine.sustain(true);
            else if (m.isSustainPedalOff()) engine.sustain(false);
            else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
        }
        renderTo(total);
        int pos = scopePos.load();
        for (int i = 0; i < total; ++i) { scope[size_t(pos)] = left[i]; pos = (pos + 1) % int(scope.size()); }
        scopePos = pos;
        phase = float(engine.phaseForDisplay());
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DesmoSynth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override { if (auto xml = toXml()) copyXmlToBinary(*xml, data); }
    void setStateInformation(const void* data, int size) override { if (auto xml = getXmlFromBinary(data, size)) fromXml(*xml); }

private:
    void run() override { while (!threadShouldExit()) { rebuildIfNeeded(); wait(30); } }
    void publish(const std::shared_ptr<const desmo::Wavetable>& table) {
        keep.push_back(table);
        { const juce::SpinLock::ScopedLockType sl(tableLock); pending = table; }
        // tables are only ever freed here, never on the audio thread
        keep.erase(std::remove_if(keep.begin(), keep.end(), [](const auto& t) { return t.use_count() == 1; }), keep.end());
    }
    desmo::Engine engine;
    juce::String formula;
    desmo::Macro built;
    juce::CriticalSection buildLock;
    mutable juce::SpinLock tableLock;
    std::shared_ptr<const desmo::Wavetable> pending;
    std::vector<std::shared_ptr<const desmo::Wavetable>> keep;
};

namespace {
const juce::Colour kMint(0xff00ffaa), kMagenta(0xffff007f), kDark(0xff101216);

struct Neon : juce::LookAndFeel_V4 {
    Neon() {
        setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack); setColour(juce::TextEditor::textColourId, kMint);
        setColour(juce::CaretComponent::caretColourId, kMint); setColour(juce::TextEditor::highlightColourId, kMint.withAlpha(0.3f));
        setColour(juce::ComboBox::textColourId, juce::Colour(0xffdfe4ec)); setColour(juce::ComboBox::arrowColourId, kMint);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff14161b));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kMint.withAlpha(0.2f)); setColour(juce::PopupMenu::highlightedTextColourId, kMint);
        setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff0c0d10)); setColour(juce::TooltipWindow::outlineColourId, kMint.withAlpha(0.5f));
        setColour(juce::BubbleComponent::backgroundColourId, juce::Colour(0xff0c0d10)); setColour(juce::BubbleComponent::outlineColourId, kMagenta);
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    }
    static void well(juce::Graphics& g, juce::Rectangle<float> r, float radius) {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff07080a), 0, r.getY(), juce::Colour(0xff14171c), 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(juce::Colours::black.withAlpha(0.8f)); g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.09f)); g.drawHorizontalLine(int(r.getBottom()), r.getX() + radius, r.getRight() - radius);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float from, float to, juce::Slider& s) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(5);
        const float r = juce::jmin(area.getWidth(), area.getHeight()) / 2, cx = area.getCentreX(), cy = area.getCentreY(), angle = from + pos * (to - from);
        const auto accent = s.findColour(juce::Slider::rotarySliderFillColourId);
        const bool hot = s.isMouseOverOrDragging();
        const float zero = s.getMinimum() < 0 ? (from + to) / 2 : from;        // bipolar knobs start at 12 o'clock
        juce::Path back, arc;
        back.addCentredArc(cx, cy, r, r, 0, from, to, true);
        arc.addCentredArc(cx, cy, r, r, 0, juce::jmin(zero, angle), juce::jmax(zero, angle), true);
        const juce::PathStrokeType::JointStyle j = juce::PathStrokeType::curved; const auto cap = juce::PathStrokeType::rounded;
        g.setColour(juce::Colour(0xff08090b)); g.strokePath(back, juce::PathStrokeType(5.0f, j, cap));
        g.setColour(accent.withAlpha(hot ? 0.28f : 0.14f)); g.strokePath(arc, juce::PathStrokeType(10.0f, j, cap));
        g.setColour(accent); g.strokePath(arc, juce::PathStrokeType(3.2f, j, cap));
        const float body = r * 0.74f;
        g.setColour(juce::Colours::black.withAlpha(0.45f)); g.fillEllipse(cx - body, cy - body + 3, body * 2, body * 2);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff6a707b), cx, cy - body, juce::Colour(0xff15171b), cx, cy + body, false));
        g.fillEllipse(cx - body, cy - body, body * 2, body * 2);
        const float face = body * 0.82f;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff25282f), cx, cy - face, juce::Colour(0xff3a3f49), cx, cy + face, false));
        g.fillEllipse(cx - face, cy - face, face * 2, face * 2);
        juce::Path pointer;
        pointer.addRoundedRectangle(-1.6f, -face + 2, 3.2f, face * 0.55f, 1.6f);
        g.setColour(hot ? juce::Colours::white : accent.brighter(0.5f));
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(cx, cy));
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(1);
        const bool main = b.getButtonText() == "APPLY";
        const auto accent = main ? kMint : juce::Colour(0xff8a93a3);
        g.setGradientFill(juce::ColourGradient(juce::Colour(down ? 0xff14161a : 0xff3b404a), 0, r.getY(), juce::Colour(0xff1b1d23), 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, 6);
        if (main) { g.setColour(kMint.withAlpha(over ? 0.28f : 0.14f)); g.fillRoundedRectangle(r, 6); }
        g.setColour(accent.withAlpha(over || main ? 0.9f : 0.35f)); g.drawRoundedRectangle(r, 6, 1.2f);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::FontOptions(14.0f, juce::Font::bold); }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override {
        well(g, juce::Rectangle<float>(0, 0, float(w), float(h)).reduced(1), 6);
        if (box.isMouseOver(true)) { g.setColour(kMint.withAlpha(0.5f)); g.drawRoundedRectangle(1.0f, 1.0f, w - 2.0f, h - 2.0f, 6, 1); }
        juce::Path tri; tri.addTriangle(w - 17.0f, h / 2.0f - 3, w - 7.0f, h / 2.0f - 3, w - 12.0f, h / 2.0f + 4);
        g.setColour(kMint); g.fillPath(tri);
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::FontOptions(14.0f); }
};

void screen(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accent, const char* title) {
    Neon::well(g, r, 10);
    g.setColour(accent.withAlpha(0.07f));
    for (int i = 1; i < 12; ++i) g.drawVerticalLine(int(r.getWidth() * i / 12), 6, r.getHeight() - 6);
    for (int i = 1; i < 6; ++i) g.drawHorizontalLine(int(r.getHeight() * i / 6), 6, r.getWidth() - 6);
    g.setColour(accent.withAlpha(0.18f)); g.drawHorizontalLine(int(r.getCentreY()), 6, r.getWidth() - 6);
    g.setColour(accent.withAlpha(0.75f)); g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText(title, 12, 7, 260, 14, juce::Justification::centredLeft);
}

struct MathGraph : juce::Component, juce::SettableTooltipClient {
    DesmoProcessor& proc; float startLevel = 0;
    explicit MathGraph(DesmoProcessor& p) : proc(p) { setTooltip("Drag up or down to change the wave level"); }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        screen(g, r, kMagenta, "WAVE  f(x,t)");
        const auto table = proc.displayTable(); if (!table) return;
        const float level = proc.state.getRawParameterValue("level")->load();
        auto at = [&](double x) { return r.getCentreY() - table->read(x, 0, 0, 0) * level * (r.getHeight() * 0.42f); };
        juce::Path path; path.startNewSubPath(0, at(0));
        for (int px = 1; px < getWidth(); ++px) path.lineTo(float(px), at(double(px) / getWidth() * 0.9999));
        juce::Path area(path); area.lineTo(r.getWidth(), r.getCentreY()); area.lineTo(0, r.getCentreY()); area.closeSubPath();
        g.setColour(kMagenta.withAlpha(0.13f)); g.fillPath(area);
        g.setColour(kMagenta.withAlpha(0.10f)); g.strokePath(path, juce::PathStrokeType(12));
        g.setColour(kMagenta.withAlpha(0.28f)); g.strokePath(path, juce::PathStrokeType(6));
        g.setColour(kMagenta.brighter(0.2f)); g.strokePath(path, juce::PathStrokeType(2.2f));
        const float ph = proc.phase.load();
        if (ph >= 0) { g.setColour(kMagenta.withAlpha(0.4f)); g.fillEllipse(ph * r.getWidth() - 10, at(ph) - 10, 20, 20); g.setColour(juce::Colours::white); g.fillEllipse(ph * r.getWidth() - 4, at(ph) - 4, 8, 8); }
    }
    void mouseDown(const juce::MouseEvent&) override { startLevel = proc.state.getRawParameterValue("level")->load(); proc.state.getParameter("level")->beginChangeGesture(); }
    void mouseDrag(const juce::MouseEvent& e) override { proc.state.getParameter("level")->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, startLevel - e.getDistanceFromDragStartY() / 200.0f)); }
    void mouseUp(const juce::MouseEvent&) override { proc.state.getParameter("level")->endChangeGesture(); }
};

struct ScopeGraph : juce::Component, juce::SettableTooltipClient {
    struct Particle { float x, y, vx, vy, life; };
    DesmoProcessor& proc; std::vector<Particle> particles; juce::Random random; int lastIndex = -1;
    explicit ScopeGraph(DesmoProcessor& p) : proc(p) { setTooltip("Draw the volume envelope with the mouse. Double-click to reset."); }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        screen(g, r, kMint, "SCOPE  +  ENVELOPE (draw)");
        const int size = int(proc.scope.size()), end = proc.scopePos.load();
        int start = (end - 1100 + size * 2) % size;
        for (int i = 0; i < 500; ++i) { const int j = (start - i + size) % size; if (proc.scope[size_t(j)] >= 0 && proc.scope[size_t((j - 1 + size) % size)] < 0) { start = j; break; } }
        juce::Path path;
        for (int px = 0; px < getWidth(); ++px) {
            const float s = proc.scope[size_t((start + px * 1000 / getWidth()) % size)];
            const float y = r.getCentreY() - s * r.getHeight() * 0.45f;
            if (px == 0) path.startNewSubPath(0, y); else path.lineTo(float(px), y);
            if (std::abs(s) > 0.35f && particles.size() < 140 && random.nextInt(40) == 0)
                particles.push_back({float(px), y, random.nextFloat() * 2 - 1, random.nextFloat() * 2 - 1, 1.0f});
        }
        g.setColour(kMint.withAlpha(0.10f)); g.strokePath(path, juce::PathStrokeType(10));
        g.setColour(kMint.withAlpha(0.25f)); g.strokePath(path, juce::PathStrokeType(5));
        g.setColour(kMint); g.strokePath(path, juce::PathStrokeType(1.5f));
        for (auto& p : particles) { p.x += p.vx; p.y += p.vy; p.life -= 0.05f; g.setColour(kMint.withAlpha(juce::jmax(0.0f, p.life))); g.fillEllipse(p.x, p.y, 3, 3); }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0; }), particles.end());
        juce::Path env;
        for (int i = 0; i < kEnvPoints; ++i) {
            const float x = i * r.getWidth() / (kEnvPoints - 1), y = r.getBottom() - 6 - proc.drawn[size_t(i)].load() * (r.getHeight() - 34);
            if (i == 0) env.startNewSubPath(x, y); else env.lineTo(x, y);
        }
        g.setColour(juce::Colours::white.withAlpha(0.6f)); g.strokePath(env, juce::PathStrokeType(1.5f));
    }
    void draw(const juce::MouseEvent& e) {
        const int i = juce::jlimit(0, kEnvPoints - 1, juce::roundToInt(e.position.x / getWidth() * (kEnvPoints - 1)));
        const float v = juce::jlimit(0.0f, 1.0f, (getHeight() - 6 - e.position.y) / (getHeight() - 34));
        const int from = lastIndex < 0 ? i : lastIndex; const float before = proc.drawn[size_t(from)];
        for (int k = juce::jmin(from, i); k <= juce::jmax(from, i); ++k) proc.drawn[size_t(k)] = i == from ? v : before + (v - before) * float(k - from) / float(i - from);
        lastIndex = i;
    }
    void mouseDown(const juce::MouseEvent& e) override { lastIndex = -1; draw(e); }
    void mouseDrag(const juce::MouseEvent& e) override { draw(e); }
    void mouseDoubleClick(const juce::MouseEvent&) override { for (auto& v : proc.drawn) v = 1.0f; }
};

const char* tipFor(const juce::String& id) {
    static const std::pair<const char*, const char*> tips[] = {
        {"a", "Macro a - use it in the formula"}, {"b", "Macro b"}, {"c", "Macro c"}, {"d", "Macro d"}, {"curve", "Bends the waveform"},
        {"humanize", "Slow random pitch drift"}, {"subLevel", "Second oscillator, one octave down"}, {"texture", "Attack noises + wavefolding and rumble"},
        {"fm", "Phase modulation amount"}, {"glide", "Portamento time"}, {"envCut", "Mod envelope to filter cutoff"}, {"level", "Wave level"}};
    for (auto& t : tips) if (id == t.first) return t.second;
    return nullptr;
}
}

class DesmoEditor : public juce::AudioProcessorEditor, private juce::Timer {
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<Apvts::SliderAttachment> link; };
    struct Choice { juce::ComboBox box; std::unique_ptr<Apvts::ComboBoxAttachment> link; };
    static constexpr int W = 1100, H = 750;
public:
    explicit DesmoEditor(DesmoProcessor& p)
        : AudioProcessorEditor(p), proc(p), math(p), scopeView(p), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard) {
        setLookAndFeel(&look);
        formula.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        formula.setColour(juce::TextEditor::focusedOutlineColourId, kMint.withAlpha(0.6f));
        content.setSize(W, H);
        content.background = makeMetal();
        addAndMakeVisible(content);

        formula.setFont(juce::FontOptions(18.0f));
        formula.setText(p.getFormula(), false);
        formula.setCaretPosition(0);
        formula.setJustification(juce::Justification::centredLeft);
        formula.onReturnKey = [this] { apply(); };
        apply_.onClick = [this] { apply(); };
        for (const auto* cat : {"Classic", "Leads", "Basses", "Plucks", "Pads", "Keys", "FX"}) {
            presets.addSectionHeading(cat);
            int item = 1; for (const auto& pre : desmo::factoryPresets()) { if (juce::String(pre.category) == cat) presets.addItem(pre.name, item); ++item; }
        }
        presets.setTextWhenNothingSelected("Custom");
        presets.setSelectedId(p.preset + 1, juce::dontSendNotification);
        presets.onChange = [this] { if (presets.getSelectedId() > 0) { proc.loadPreset(presets.getSelectedId() - 1); formula.setText(proc.getFormula(), false); formula.setCaretPosition(0); showError({}); } };
        save.onClick = [this] { choose(true); };
        load.onClick = [this] { choose(false); };
        error.setColour(juce::Label::textColourId, kMagenta.brighter(0.3f));
        error.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        for (auto* c : std::initializer_list<juce::Component*>{&formula, &apply_, &presets, &save, &load, &error, &math, &scopeView, &keys}) content.addAndMakeVisible(c);
        formula.setBounds(322, 17, 340, 34); apply_.setBounds(672, 17, 78, 34); presets.setBounds(760, 17, 182, 34);
        save.setBounds(950, 17, 62, 34); load.setBounds(1018, 17, 62, 34); error.setBounds(256, 53, 700, 16);
        math.setBounds(14, 74, 532, 218); scopeView.setBounds(554, 74, 532, 218);

        // MACROS / OSCILLATOR
        addRow({"a", "b", "c", "d"}, {"A", "B", "C", "D"}, 18, 326, 83, kMagenta);
        addRow({"level", "curve", "humanize", "subLevel", "texture", "fm", "glide"}, {"Level", "Curve", "Humanize", "Sub", "Texture", "FM", "Glide"}, 368, 326, 102, kMint);
        // FILTER / MACRO MODULATION / AMP ENVELOPE
        addRow({"cutoff", "reso", "envCut"}, {"Cutoff", "Reso", "Env Amt"}, 18, 442, 111, kMagenta);
        addRow({"envA", "envB", "envC", "envD"}, {"to A", "to B", "to C", "to D"}, 366, 442, 83, kMagenta);
        addRow({"attack", "decay", "sustain", "release"}, {"Attack", "Decay", "Sustain", "Release"}, 716, 442, 91, kMint);
        // MOD ENVELOPE / EFFECTS
        addRow({"modAttack", "modDecay", "modSustain", "modRelease"}, {"Attack", "Decay", "Sustain", "Release"}, 18, 558, 83, kMagenta);
        addRow({"drive", "width", "chorus", "reverb", "comp"}, {"Drive", "Width", "Chorus", "Reverb", "Comp"}, 368, 558, 109, kMint);

        addChoice("mode", {204, 420, 144, 20});
        addChoice("distType", {770, 536, 148, 20});
        addChoice("oversample", {928, 536, 152, 20});

        keys.setOctaveForMiddleC(5);
        keys.setAvailableRange(48, 72);
        keys.setKeyWidth(1072.0f / 15.0f);                    // two octaves
        keys.setScrollButtonsVisible(false);
        keys.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour(0xffd9dde4));
        keys.setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff000000));
        keys.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour(0xff3a3f48));
        keys.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, kMint);
        keys.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, kMint.withAlpha(0.35f));
        keys.setBounds(14, 650, 1072, 86);

        setResizable(true, true);
        setResizeLimits(850, 580, 1700, 1160);
        getConstrainer()->setFixedAspectRatio(double(W) / H);
        setSize(W, H);
        startTimerHz(30);
    }
    ~DesmoEditor() override { setLookAndFeel(nullptr); }
    void resized() override { content.setTransform(juce::AffineTransform::scale(float(getWidth()) / W, float(getHeight()) / H)); }

private:
    struct Panel : juce::Component {
        juce::Image background;
        void paint(juce::Graphics& g) override { g.drawImageAt(background, 0, 0); }
    };
    static juce::Image makeMetal() {
        juce::Image image(juce::Image::RGB, W, H, true);
        juce::Graphics g(image);
        juce::Random r(7);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2b2f36), 0, 0, juce::Colour(0xff17191d), 0, H, false));
        g.fillAll();
        for (int i = 0; i < 5000; ++i) {                        // brushed streaks
            g.setColour((r.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(0.03f));
            g.fillRect(r.nextInt(W) - 60, r.nextInt(H), 40 + r.nextInt(220), 1);
        }
        for (int i = 0; i < 60; ++i) {                          // scratches
            g.setColour(juce::Colours::white.withAlpha(0.06f));
            const float x = r.nextFloat() * W, y = r.nextFloat() * H;
            g.drawLine(x, y, x + r.nextFloat() * 60 - 30, y + r.nextFloat() * 20 - 10, 0.7f);
        }
        for (auto pt : {juce::Point<int>(9, 9), juce::Point<int>(W - 9, 9), juce::Point<int>(9, H - 9), juce::Point<int>(W - 9, H - 9)}) {
            g.setColour(juce::Colour(0xff8b919c)); g.fillEllipse(pt.x - 6.0f, pt.y - 6.0f, 12, 12);
            g.setColour(juce::Colour(0xff2a2d33)); g.drawLine(pt.x - 4.0f, pt.y - 4.0f, pt.x + 4.0f, pt.y + 4.0f, 2);
        }
        auto panel = [&](int x, int y, int w, int h, const char* title, juce::Colour accent) {
            const juce::Rectangle<float> r{float(x), float(y), float(w), float(h)};
            g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillRoundedRectangle(r.translated(0, 3), 9);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xe6292d35), 0, r.getY(), juce::Colour(0xe61a1c22), 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 9);
            g.setColour(juce::Colours::white.withAlpha(0.10f)); g.drawRoundedRectangle(r.reduced(0.5f), 9, 1);
            g.setColour(accent); g.fillRoundedRectangle(r.getX() + 10, r.getY() + 8, 3, 11, 1.5f);
            g.setColour(juce::Colour(0xffc7ced9)); g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
            g.drawText(title, x + 19, y + 6, w - 24, 15, juce::Justification::centredLeft);
        };
        panel(14, 300, 340, 108, "MACROS", kMagenta);      panel(362, 300, 724, 108, "OSCILLATOR", kMint);
        panel(14, 416, 340, 108, "FILTER", kMagenta);      panel(362, 416, 340, 108, "ENVELOPE TO MACROS", kMagenta);
        panel(710, 416, 376, 108, "AMP ENVELOPE", kMint);
        panel(14, 532, 340, 108, "MOD ENVELOPE", kMagenta); panel(362, 532, 724, 108, "EFFECTS", kMint);
        g.setFont(juce::FontOptions(31.0f, juce::Font::bold));
        g.setColour(kMint.withAlpha(0.25f)); g.drawText("DESMO", 24, 19, 130, 36, juce::Justification::centredLeft);
        g.setColour(kMint); g.drawText("DESMO", 22, 17, 130, 36, juce::Justification::centredLeft);
        g.setColour(juce::Colours::white); g.drawText("SYNTH", 127, 17, 130, 36, juce::Justification::centredLeft);
        g.setColour(kMagenta); g.fillRoundedRectangle(24, 54, 190, 2, 1);
        Neon::well(g, {256, 17, 408, 34}, 7);
        g.setColour(kMagenta); g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
        g.drawText("f(x,t) =", 260, 17, 62, 34, juce::Justification::centred);
        return image;
    }
    void addRow(std::initializer_list<const char*> ids, std::initializer_list<const char*> names, int x, int y, int step, juce::Colour accent) {
        auto name = names.begin();
        for (const char* id : ids) {
            auto* k = knobs.add(new Knob());
            auto* param = proc.state.getParameter(id);
            k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            k->slider.setPopupDisplayEnabled(true, false, &content);
            k->slider.setColour(juce::Slider::rotarySliderFillColourId, accent);
            k->slider.setTooltip(tipFor(id) ? juce::String(tipFor(id)) : param->getName(40));
            k->link = std::make_unique<Apvts::SliderAttachment>(proc.state, id, k->slider);
            k->slider.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100)) + " %"; };
            k->label.setText(juce::String(*name++).toUpperCase(), juce::dontSendNotification);
            k->label.setJustificationType(juce::Justification::centred);
            k->label.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            k->label.setColour(juce::Label::textColourId, juce::Colour(0xff9aa3b2));
            content.addAndMakeVisible(k->slider); content.addAndMakeVisible(k->label);
            k->slider.setBounds(x, y + 14, step, 62);
            k->label.setBounds(x, y + 63, step, 16);
            x += step;
        }
    }
    void addChoice(const char* id, juce::Rectangle<int> bounds) {
        auto* c = choices.add(new Choice());
        c->box.addItemList(dynamic_cast<juce::AudioParameterChoice*>(proc.state.getParameter(id))->choices, 1);
        c->link = std::make_unique<Apvts::ComboBoxAttachment>(proc.state, id, c->box);
        content.addAndMakeVisible(c->box);
        c->box.setBounds(bounds);
    }
    void showError(const juce::String& message) {
        error.setText(message, juce::dontSendNotification);
        formula.setColour(juce::TextEditor::outlineColourId, message.isEmpty() ? juce::Colours::transparentBlack : juce::Colours::red);
        formula.setColour(juce::TextEditor::focusedOutlineColourId, message.isEmpty() ? kMint : juce::Colours::red);
        formula.repaint();
    }
    void apply() {
        const auto message = proc.setFormula(formula.getText());
        showError(message);
        if (message.isEmpty()) presets.setSelectedId(0, juce::dontSendNotification);
    }
    void choose(bool saving) {
        chooser = std::make_unique<juce::FileChooser>(saving ? "Save preset" : "Load preset",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.xml");
        const int flags = saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting
                                 : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(flags, [this, saving](const juce::FileChooser& fc) {
            const auto file = fc.getResult();
            if (file == juce::File()) return;
            if (saving) {
                const auto xml = proc.toXml();
                showError(xml && xml->writeTo(file.withFileExtension("xml")) ? juce::String() : juce::String("Could not save the file"));
            } else {
                const auto xml = juce::XmlDocument::parse(file);
                if (xml && proc.fromXml(*xml)) { formula.setText(proc.getFormula(), false); formula.setCaretPosition(0); presets.setSelectedId(0, juce::dontSendNotification); showError({}); }
                else showError("This is not a DesmoSynth preset");
            }
        });
    }
    void timerCallback() override { math.repaint(); scopeView.repaint(); }

    DesmoProcessor& proc;
    Neon look;
    Panel content;
    juce::TooltipWindow tooltips{this, 600};
    juce::TextEditor formula;
    juce::TextButton apply_{"APPLY"}, save{"SAVE"}, load{"LOAD"};
    juce::ComboBox presets;
    juce::Label error;
    MathGraph math;
    ScopeGraph scopeView;
    juce::MidiKeyboardComponent keys;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Choice> choices;
    std::unique_ptr<juce::FileChooser> chooser;
};

juce::AudioProcessorEditor* DesmoProcessor::createEditor() { return new DesmoEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DesmoProcessor(); }
