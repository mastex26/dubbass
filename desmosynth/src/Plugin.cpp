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
        setColour(juce::TextEditor::backgroundColourId, kDark); setColour(juce::TextEditor::textColourId, kMint);
        setColour(juce::ComboBox::backgroundColourId, kDark); setColour(juce::TextButton::buttonColourId, kDark);
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3a3f48)); setColour(juce::PopupMenu::backgroundColourId, kDark);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float from, float to, juce::Slider& s) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(8);
        const float r = juce::jmin(area.getWidth(), area.getHeight()) / 2, cx = area.getCentreX(), cy = area.getCentreY(), angle = from + pos * (to - from);
        const auto accent = s.findColour(juce::Slider::rotarySliderFillColourId);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4f59), cx, cy - r, juce::Colour(0xff15171b), cx, cy + r, false));
        g.fillEllipse(cx - r * 0.72f, cy - r * 0.72f, r * 1.44f, r * 1.44f);
        juce::Path back, arc;
        back.addCentredArc(cx, cy, r, r, 0, from, to, true); arc.addCentredArc(cx, cy, r, r, 0, from, angle, true);
        g.setColour(juce::Colour(0xff262a31)); g.strokePath(back, juce::PathStrokeType(4.0f));
        g.setColour(accent.withAlpha(0.25f)); g.strokePath(arc, juce::PathStrokeType(9.0f));
        g.setColour(accent); g.strokePath(arc, juce::PathStrokeType(3.0f));
        g.drawLine(cx + std::sin(angle) * r * 0.25f, cy - std::cos(angle) * r * 0.25f, cx + std::sin(angle) * r * 0.68f, cy - std::cos(angle) * r * 0.68f, 2.5f);
    }
};

struct MathGraph : juce::Component, juce::SettableTooltipClient {
    DesmoProcessor& proc; float startLevel = 0;
    explicit MathGraph(DesmoProcessor& p) : proc(p) { setTooltip("Drag up or down to change the wave level"); }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(kDark); g.fillRoundedRectangle(r, 8);
        g.setColour(juce::Colour(0xff242830));
        for (int i = 1; i < 8; ++i) g.drawVerticalLine(int(r.getWidth() * i / 8), 4, r.getHeight() - 4);
        g.drawHorizontalLine(int(r.getCentreY()), 4, r.getWidth() - 4);
        const auto table = proc.displayTable(); if (!table) return;
        const float level = proc.state.getRawParameterValue("level")->load();
        auto at = [&](double x) { return r.getCentreY() - table->read(x, 0, 0, 0) * level * (r.getHeight() * 0.42f); };
        juce::Path path; path.startNewSubPath(0, at(0));
        for (int px = 1; px < getWidth(); ++px) path.lineTo(float(px), at(double(px) / getWidth() * 0.9999));
        g.setColour(kMagenta.withAlpha(0.2f)); g.strokePath(path, juce::PathStrokeType(8));
        g.setColour(kMagenta); g.strokePath(path, juce::PathStrokeType(2));
        const float ph = proc.phase.load();
        if (ph >= 0) { g.setColour(juce::Colours::white); g.fillEllipse(ph * r.getWidth() - 5, at(ph) - 5, 10, 10); }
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
        g.setColour(kDark); g.fillRoundedRectangle(r, 8);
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
        g.setColour(kMint.withAlpha(0.2f)); g.strokePath(path, juce::PathStrokeType(7));
        g.setColour(kMint); g.strokePath(path, juce::PathStrokeType(1.5f));
        for (auto& p : particles) { p.x += p.vx; p.y += p.vy; p.life -= 0.05f; g.setColour(kMint.withAlpha(juce::jmax(0.0f, p.life))); g.fillEllipse(p.x, p.y, 3, 3); }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0; }), particles.end());
        juce::Path env;
        for (int i = 0; i < kEnvPoints; ++i) {
            const float x = i * r.getWidth() / (kEnvPoints - 1), y = r.getBottom() - 6 - proc.drawn[size_t(i)].load() * (r.getHeight() - 12);
            if (i == 0) env.startNewSubPath(x, y); else env.lineTo(x, y);
        }
        g.setColour(juce::Colours::white.withAlpha(0.6f)); g.strokePath(env, juce::PathStrokeType(1.5f));
    }
    void draw(const juce::MouseEvent& e) {
        const int i = juce::jlimit(0, kEnvPoints - 1, juce::roundToInt(e.position.x / getWidth() * (kEnvPoints - 1)));
        const float v = juce::jlimit(0.0f, 1.0f, (getHeight() - 6 - e.position.y) / (getHeight() - 12));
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
        content.setSize(W, H);
        content.background = makeMetal();
        addAndMakeVisible(content);

        formula.setFont(juce::FontOptions(18.0f));
        formula.setText(p.getFormula(), false);
        formula.onReturnKey = [this] { apply(); };
        apply_.onClick = [this] { apply(); };
        int item = 1; for (const auto& pre : desmo::factoryPresets()) presets.addItem(pre.name, item++);
        presets.setTextWhenNothingSelected("Presets");
        presets.setSelectedId(p.preset + 1, juce::dontSendNotification);
        presets.onChange = [this] { if (presets.getSelectedId() > 0) { proc.loadPreset(presets.getSelectedId() - 1); formula.setText(proc.getFormula(), false); showError({}); } };
        save.onClick = [this] { choose(true); };
        load.onClick = [this] { choose(false); };
        error.setColour(juce::Label::textColourId, kMagenta);
        for (auto* c : std::initializer_list<juce::Component*>{&formula, &apply_, &presets, &save, &load, &error, &math, &scopeView, &keys}) content.addAndMakeVisible(c);
        formula.setBounds(228, 14, 440, 34); apply_.setBounds(676, 14, 80, 34); presets.setBounds(766, 14, 170, 34);
        save.setBounds(944, 14, 62, 34); load.setBounds(1012, 14, 62, 34); error.setBounds(228, 50, 700, 20);
        math.setBounds(18, 74, 527, 232); scopeView.setBounds(555, 74, 527, 232);

        const char* rows[3][11] = {
            {"level", "a", "b", "c", "d", "curve", "humanize", "subLevel", "texture", "fm", "glide"},
            {"cutoff", "reso", "envCut", "envA", "envB", "envC", "envD", "attack", "decay", "sustain", "release"},
            {"modAttack", "modDecay", "modSustain", "modRelease", "drive", "width", "chorus", "reverb", "comp", nullptr, nullptr}};
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 11 && rows[row][col]; ++col) {
                auto* k = knobs.add(new Knob());
                const juce::String id(rows[row][col]);
                auto* param = p.state.getParameter(id);
                k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
                k->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
                k->slider.setPopupDisplayEnabled(true, false, &content);
                k->slider.setColour(juce::Slider::rotarySliderFillColourId, row == 1 ? kMagenta : kMint);
                k->slider.setTooltip(tipFor(id) ? juce::String(tipFor(id)) : param->getName(40));
                k->link = std::make_unique<Apvts::SliderAttachment>(p.state, id, k->slider);
                k->label.setText(param->getName(40), juce::dontSendNotification);
                k->label.setJustificationType(juce::Justification::centred);
                k->label.setFont(juce::FontOptions(13.0f));
                content.addAndMakeVisible(k->slider); content.addAndMakeVisible(k->label);
                k->slider.setBounds(11 + col * 98, 316 + row * 105, 98, 80);
                k->label.setBounds(11 + col * 98, 394 + row * 105, 98, 18);
            }
        const char* choiceIds[] = {"mode", "distType", "oversample"};
        for (int i = 0; i < 3; ++i) {
            auto* c = choices.add(new Choice());
            auto* param = dynamic_cast<juce::AudioParameterChoice*>(p.state.getParameter(choiceIds[i]));
            c->box.addItemList(param->choices, 1);
            c->link = std::make_unique<Apvts::ComboBoxAttachment>(p.state, choiceIds[i], c->box);
            content.addAndMakeVisible(c->box);
            c->box.setBounds(903, 532 + i * 32, 176, 26);
        }
        keys.setOctaveForMiddleC(5);
        keys.setKeyWidth(1064.0f / 14.0f);                    // two octaves
        keys.setAvailableRange(48, 71);
        keys.setScrollButtonsVisible(false);
        keys.setBounds(18, 640, 1064, 96);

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
        g.setFont(juce::FontOptions(28.0f, juce::Font::bold));
        g.setColour(kMint); g.drawText("Desmo", 22, 14, 96, 34, juce::Justification::centredLeft);
        g.setColour(kMagenta); g.drawText("Synth", 113, 14, 90, 34, juce::Justification::centredLeft);
        g.setColour(juce::Colours::white.withAlpha(0.6f)); g.setFont(juce::FontOptions(13.0f));
        g.drawText("f(x,t) =", 165, 50, 60, 20, juce::Justification::centredRight);
        return image;
    }
    void showError(const juce::String& message) {
        error.setText(message, juce::dontSendNotification);
        formula.setColour(juce::TextEditor::outlineColourId, message.isEmpty() ? juce::Colour(0xff3a3f48) : juce::Colours::red);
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
                if (xml && proc.fromXml(*xml)) { formula.setText(proc.getFormula(), false); presets.setSelectedId(0, juce::dontSendNotification); showError({}); }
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
