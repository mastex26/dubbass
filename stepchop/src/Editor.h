// Y2K dance-machine window.
namespace ui {
const juce::Colour kLane[4] = {juce::Colour(0xffff2d95), juce::Colour(0xff00d8ff), juce::Colour(0xff9dff00), juce::Colour(0xffffb000)};
const char* const kLaneName[4] = {"KICK", "SNARE", "HAT", "PERC"};

inline void chrome(juce::Graphics& g, juce::Rectangle<float> r, float radius) {
    juce::ColourGradient grad(juce::Colour(0xfff4f7ff), 0, r.getY(), juce::Colour(0xff9aa3c0), 0, r.getBottom(), false);
    grad.addColour(0.45, juce::Colour(0xffc4cbe0)); grad.addColour(0.52, juce::Colour(0xff6c7496));
    g.setGradientFill(grad); g.fillRoundedRectangle(r, radius);
    g.setColour(juce::Colour(0xff0a0718)); g.fillRoundedRectangle(r.reduced(4), radius - 3);
}

struct Look : juce::LookAndFeel_V4 {
    Look() {
        setColour(juce::ComboBox::textColourId, juce::Colours::white); setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1a1030));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kLane[0]); setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(1.5f);
        auto base = b.findColour(juce::TextButton::buttonColourId);
        if (b.getToggleState()) base = b.findColour(juce::TextButton::buttonOnColourId);
        if (over) base = base.brighter(0.2f); if (down) base = base.darker(0.3f);
        const float radius = r.getHeight() * 0.42f;
        g.setGradientFill(juce::ColourGradient(base.brighter(0.5f), 0, r.getY(), base.darker(0.45f), 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, radius);
        g.setColour(juce::Colours::white.withAlpha(0.35f)); g.fillRoundedRectangle(r.reduced(4, 2).removeFromTop(r.getHeight() * 0.38f), radius * 0.6f);
        g.setColour(juce::Colour(0xffdfe4f5)); g.drawRoundedRectangle(r, radius, 1.4f);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int h) override { return juce::FontOptions(juce::jmin(15.0f, h * 0.46f), juce::Font::bold); }
    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override {
        g.setFont(getTextButtonFont(b, b.getHeight()));
        g.setColour(juce::Colours::black.withAlpha(0.6f)); g.drawText(b.getButtonText(), b.getLocalBounds().translated(0, 1), juce::Justification::centred);
        g.setColour(juce::Colours::white); g.drawText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override {
        chrome(g, {0, 0, float(w), float(h)}, 8);
        juce::Path tri; tri.addTriangle(w - 19.0f, h / 2.0f - 3, w - 9.0f, h / 2.0f - 3, w - 14.0f, h / 2.0f + 4); g.setColour(kLane[1]); g.fillPath(tri);
    }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override {
        const juce::Rectangle<float> track(float(x), y + h / 2.0f - 4, float(w), 8);
        g.setColour(juce::Colour(0xff0a0718)); g.fillRoundedRectangle(track, 4);
        g.setGradientFill(juce::ColourGradient(kLane[1], track.getX(), 0, kLane[0], track.getRight(), 0, false)); g.fillRoundedRectangle(track.withRight(pos), 4);
        chrome(g, {pos - 8, y + h / 2.0f - 11, 16, 22}, 6);
    }
};

// One of the four dance arrows.
struct Arrow : juce::Component {
    ChopProcessor& proc; const int lane; float glow = 0; int seen = 0;
    Arrow(ChopProcessor& p, int l) : proc(p), lane(l) {}
    void tick() { const int now = proc.flash[size_t(lane)]; if (now != seen) { seen = now; glow = 1; } else glow *= 0.78f; repaint(); }
    void paint(juce::Graphics& g) override {
        const float s = 112, bounce = glow * glow;
        juce::Path arrow;                                               // pointing up, centred on 0,0
        arrow.startNewSubPath(0, -s / 2); arrow.lineTo(s / 2, 0); arrow.lineTo(s * 0.22f, 0); arrow.lineTo(s * 0.22f, s / 2);
        arrow.lineTo(-s * 0.22f, s / 2); arrow.lineTo(-s * 0.22f, 0); arrow.lineTo(-s / 2, 0); arrow.closeSubPath();
        arrow = arrow.createPathWithRoundedCorners(9);
        const float angle = lane == 0 ? -1.5708f : lane == 1 ? 3.14159f : lane == 2 ? 0.0f : 1.5708f;
        arrow.applyTransform(juce::AffineTransform::rotation(angle).scaled(1 + 0.12f * bounce).translated(getWidth() / 2.0f, 70 - 8 * bounce));
        const auto c = kLane[lane];
        for (float w : {26.0f, 16.0f, 8.0f}) { g.setColour(c.withAlpha(0.05f + 0.22f * glow)); g.strokePath(arrow, juce::PathStrokeType(w)); }
        const auto b = arrow.getBounds();
        g.setGradientFill(juce::ColourGradient(c.brighter(0.8f + glow), 0, b.getY(), c.darker(0.5f - 0.4f * glow), 0, b.getBottom(), false));
        g.fillPath(arrow);
        { juce::Graphics::ScopedSaveState save(g); g.reduceClipRegion(arrow);
          g.setColour(juce::Colours::white.withAlpha(0.35f)); g.fillEllipse(b.getX() - 20, b.getY() - b.getHeight() * 0.45f, b.getWidth() + 40, b.getHeight() * 0.85f); }
        g.setColour(juce::Colour(0xffeef1ff)); g.strokePath(arrow, juce::PathStrokeType(4));
        g.setColour(juce::Colour(0xff0a0718)); g.strokePath(arrow, juce::PathStrokeType(1.2f));
        g.setColour(juce::Colours::white); g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        static const char* keys[4] = {"LEFT / C5", "DOWN / D5", "UP / E5", "RIGHT / F5"};
        g.drawText(juce::String(kLaneName[lane]) + "   " + keys[lane], 0, getHeight() - 18, getWidth(), 16, juce::Justification::centred);
    }
    void mouseDown(const juce::MouseEvent&) override { proc.hit(lane); }
};

// The loop as four rows of hits.
struct Grid : juce::Component {
    ChopProcessor& proc;
    explicit Grid(ChopProcessor& p) : proc(p) {}
    void paint(juce::Graphics& g) override {
        chrome(g, getLocalBounds().toFloat(), 10);
        const auto p = proc.snapshot(); const auto area = getLocalBounds().toFloat().reduced(8);
        const float row = area.getHeight() / 4, beat = area.getWidth() / float(p.beats());
        for (int bar = 0; bar < p.bars; ++bar) if ((proc.freezeBars >> bar) & 1) { g.setColour(kLane[1].withAlpha(0.18f)); g.fillRect(area.getX() + bar * 4 * beat, area.getY(), 4 * beat, area.getHeight()); }
        for (int i = 0; i <= p.bars * 16; ++i) { g.setColour(juce::Colours::white.withAlpha(i % 16 == 0 ? 0.35f : i % 4 == 0 ? 0.16f : 0.05f)); g.fillRect(area.getX() + i * beat / 4, area.getY(), 1.0f, area.getHeight()); }
        for (const auto& e : p.events) {
            const juce::Rectangle<float> cell(area.getX() + float(e.beat) * beat + 1, area.getY() + e.lane * row + 2, juce::jmax(3.0f, e.length * beat - 2), row - 4);
            g.setColour(kLane[e.lane].withAlpha(0.3f + 0.7f * e.vel)); g.fillRoundedRectangle(cell, 3);
            if (e.reverse) { g.setColour(juce::Colours::white); g.drawRoundedRectangle(cell, 3, 1.5f); }
        }
        const double pos = proc.position;
        if (pos >= 0) { g.setColour(juce::Colours::white); g.fillRect(area.getX() + float(pos) * beat, area.getY() - 2, 2.0f, area.getHeight() + 4); }
    }
};

// Waveform with slices. Drag an edge to move it, click to audition, right-click to pick the arrow.
struct Wave : juce::Component, juce::SettableTooltipClient {
    ChopProcessor& proc; int drag = -1; bool dragStart = true;
    explicit Wave(ChopProcessor& p) : proc(p) { setTooltip("Drag the edges of a slice. Right-click a slice: choose its arrow, split or delete it."); }
    std::shared_ptr<Kit> kit() const { const juce::SpinLock::ScopedLockType sl(proc.lock); auto k = proc.kits[size_t(proc.kit.load())]; return k ? k : proc.kits[0]; }
    float xOf(const Kit& k, int sample) const { return 8 + (getWidth() - 16) * float(sample) / juce::jmax(1, k.size()); }
    int sampleAt(const Kit& k, float x) const { return juce::jlimit(0, k.size(), int((x - 8) / (getWidth() - 16) * k.size())); }
    int sliceAt(const Kit& k, int sample) const { for (int i = 0; i < int(k.slices.size()); ++i) if (sample >= k.slices[size_t(i)].start && sample < k.slices[size_t(i)].end) return i; return -1; }
    void paint(juce::Graphics& g) override {
        chrome(g, getLocalBounds().toFloat(), 10);
        const auto k = kit(); const float mid = getHeight() / 2.0f, half = getHeight() / 2.0f - 14;
        for (const auto& s : k->slices) {
            const float a = xOf(*k, s.start), b = xOf(*k, s.end);
            g.setColour(kLane[s.lane].withAlpha(0.14f)); g.fillRect(a, 8.0f, b - a, getHeight() - 16.0f);
            g.setColour(kLane[s.lane]); g.fillRect(a, 8.0f, 2.0f, getHeight() - 16.0f);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold)); if (b - a > 34) g.drawText(kLaneName[s.lane], int(a) + 5, 9, int(b - a) - 6, 12, juce::Justification::centredLeft);
        }
        g.setColour(juce::Colour(0xffe8ecff));
        const int w = getWidth() - 16;
        for (int px = 0; px < w; ++px) {
            const int from = int(juce::int64(px) * k->size() / w), to = juce::jmin(k->size(), int(juce::int64(px + 1) * k->size() / w) + 1);
            float lo = 0, hi = 0; for (int i = from; i < to; ++i) { lo = juce::jmin(lo, k->left[size_t(i)]); hi = juce::jmax(hi, k->left[size_t(i)]); }
            g.fillRect(8.0f + px, mid - hi * half, 1.0f, juce::jmax(1.0f, (hi - lo) * half));
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const auto k = kit(); drag = -1;
        const int sample = sampleAt(*k, e.position.x), inside = sliceAt(*k, sample);
        if (e.mods.isPopupMenu()) { menu(k, inside, sample); return; }
        float best = 7;
        for (int i = 0; i < int(k->slices.size()); ++i) for (bool start : {true, false}) {
            const float d = std::abs(xOf(*k, start ? k->slices[size_t(i)].start : k->slices[size_t(i)].end) - e.position.x);
            if (d < best) { best = d; drag = i; dragStart = start; }
        }
        if (drag < 0 && inside >= 0) proc.hit(k->slices[size_t(inside)].lane);
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        const auto k = kit(); if (drag < 0 || drag >= int(k->slices.size())) return;
        const juce::SpinLock::ScopedLockType sl(proc.lock);
        auto& s = k->slices[size_t(drag)]; const int at = sampleAt(*k, e.position.x);
        if (dragStart) s.start = juce::jlimit(0, juce::jmax(0, s.end - 64), at); else s.end = juce::jlimit(juce::jmin(k->size(), s.start + 64), k->size(), at);
        repaint();
    }
    void menu(std::shared_ptr<Kit> k, int index, int sample) {
        juce::PopupMenu m;
        if (index >= 0) { for (int l = 0; l < 4; ++l) m.addItem(l + 1, juce::String("Arrow: ") + kLaneName[l], true, k->slices[size_t(index)].lane == l); m.addSeparator(); m.addItem(5, "Split here"); m.addItem(6, "Delete slice"); }
        else m.addItem(7, "New slice here");
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [this, k, index, sample](int r) {
            if (r == 0) return;
            const juce::SpinLock::ScopedLockType sl(proc.lock);
            if (index >= int(k->slices.size())) return;
            if (r <= 4) k->slices[size_t(index)].lane = r - 1;
            else if (r == 5 && sample > k->slices[size_t(index)].start + 64 && sample < k->slices[size_t(index)].end - 64) {
                Slice second = k->slices[size_t(index)]; second.start = sample; k->slices[size_t(index)].end = sample; k->slices.insert(k->slices.begin() + index + 1, second); }
            else if (r == 6) k->slices.erase(k->slices.begin() + index);
            else if (r == 7) { int end = k->size(); for (auto& s : k->slices) if (s.start > sample) end = juce::jmin(end, s.start); if (end - sample > 64) k->slices.push_back({sample, end, 3});
                std::sort(k->slices.begin(), k->slices.end(), [](const Slice& a, const Slice& b) { return a.start < b.start; }); }
            repaint();
        });
    }
};

// Press and drag out of this button to drop a MIDI file into the DAW.
struct DragButton : juce::TextButton {
    ChopProcessor& proc; const bool split; bool started = false;
    DragButton(ChopProcessor& p, bool s) : juce::TextButton(s ? "DRAG SPLIT" : "DRAG MIDI"), proc(p), split(s) { setTooltip("Drag this into the Piano Roll or the Channel rack"); }
    void mouseDown(const juce::MouseEvent& e) override { started = false; juce::TextButton::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (started || e.getDistanceFromDragStart() < 6) return;
        started = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles({proc.writeMidi(split).getFullPathName()}, false, this);
    }
};
}

class ChopEditor : public juce::AudioProcessorEditor, private juce::Timer {
    static constexpr int W = 1000, H = 720;
    struct Board : juce::Component {
        ChopProcessor* proc = nullptr;
        void paint(juce::Graphics& g) override {
            juce::ColourGradient sky(juce::Colour(0xff3a1470), 0, 0, juce::Colour(0xff0b0620), 0, float(H), false);
            sky.addColour(0.4, juce::Colour(0xff1c0d48)); g.setGradientFill(sky); g.fillAll();
            g.setColour(ui::kLane[1].withAlpha(0.10f));                                  // dance-floor perspective grid
            for (int i = -14; i <= 14; ++i) g.drawLine(W / 2.0f + i * 22, 60, W / 2.0f + i * 110, float(H), 1);
            for (float y = 62, d = 6; y < H; y += d, d *= 1.22f) g.drawHorizontalLine(int(y), 0, float(W));
            juce::Random r(4); for (int i = 0; i < 90; ++i) { g.setColour(juce::Colours::white.withAlpha(r.nextFloat() * 0.5f)); g.fillEllipse(r.nextFloat() * W, r.nextFloat() * 260, 2, 2); }
            const juce::Font title(juce::FontOptions(36.0f, juce::Font::bold | juce::Font::italic));
            g.setFont(title); g.setColour(ui::kLane[0]); g.drawText("STEPCHOP 2000", 23, 13, 360, 42, juce::Justification::centredLeft);
            g.setColour(ui::kLane[1]); g.drawText("STEPCHOP 2000", 18, 11, 360, 42, juce::Justification::centredLeft);
            g.setColour(juce::Colours::white); g.drawText("STEPCHOP 2000", 20, 12, 360, 42, juce::Justification::centredLeft);
            ui::chrome(g, {636, 10, 150, 48}, 12);
            const bool synced = proc->sync;
            const double shown = synced && proc->hostBpm > 0 ? proc->hostBpm.load() : double(proc->bpm.load());
            g.setColour(ui::kLane[2]); g.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 28.0f, juce::Font::bold));
            g.drawText(juce::String(shown, 1), 642, 14, 104, 40, juce::Justification::centredRight);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold)); g.drawText("BPM", 750, 26, 30, 16, juce::Justification::centredLeft);
            g.setColour(juce::Colour(0xffcfd4ee)); g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const char* labels[4] = {"MAGIC", "DUCK", "VOLUME", "FREE BPM"};
            for (int i = 0; i < 4; ++i) g.drawText(labels[i], 20 + i * 244, 448, 70, 20, juce::Justification::centredLeft);
            g.drawText("FREEZE BARS", 20, 476, 90, 24, juce::Justification::centredLeft); g.drawText("FREEZE ARROWS", 330, 476, 100, 24, juce::Justification::centredLeft);
        }
    };
public:
    explicit ChopEditor(ChopProcessor& p) : AudioProcessorEditor(p), proc(p), grid(p), wave(p), drag(p, false), dragSplit(p, true) {
        setLookAndFeel(&look);
        board.proc = &p; board.setSize(W, H); addAndMakeVisible(board);
        for (int i = 0; i < 4; ++i) { auto* a = arrows.add(new ui::Arrow(p, i)); board.addAndMakeVisible(a); a->setBounds(20 + i * 240, 62, 240, 160); }
        board.addAndMakeVisible(grid); grid.setBounds(14, 228, 972, 112);
        board.addAndMakeVisible(wave); wave.setBounds(14, 556, 972, 150);

        const juce::Colour pink(0xffd81b78), blue(0xff1478c8), green(0xff3f9a12), violet(0xff6a34c8), red(0xffd4213d), steel(0xff4a5078);
        button(rec, "REC", red, {14, 350, 110, 42}, [this] { proc.record(); });
        button(play, "PLAY", green, {130, 350, 110, 42}, [this] { if (proc.recState != 0) proc.stopRecording(); else { proc.playing = !proc.playing; proc.freeBeat = 0; } });
        button(beat, "AUTO BEAT", blue, {252, 350, 130, 42}, [this] { proc.doAutoBeat(); });
        button(magicButton, "MAGIC / REROLL", pink, {388, 350, 164, 42}, [this] { proc.doMagic(); });
        button(undo, "UNDO", steel, {564, 350, 78, 42}, [this] { proc.history(true); });
        button(redo, "REDO", steel, {648, 350, 78, 42}, [this] { proc.history(false); });
        for (auto* d : {&drag, &dragSplit}) { d->setColour(juce::TextButton::buttonColourId, violet); board.addAndMakeVisible(d); }
        drag.setBounds(738, 350, 116, 42); dragSplit.setBounds(860, 350, 126, 42);

        toggle(sync, "HOST SYNC", p.sync, {14, 400, 118, 34}); toggle(choke, "CHOKE", p.choke, {138, 400, 90, 34});
        toggle(gate, "GATE", p.gate, {234, 400, 80, 34}); toggle(midiOut, "MIDI OUT", p.midiOut, {320, 400, 108, 34});
        combo(bars, {"1 bar", "2 bars", "4 bars"}, {440, 402, 100, 30}, [this] { const int n[3] = {1, 2, 4}; if (bars.getSelectedId() > 0) proc.setBars(n[bars.getSelectedId() - 1]); });
        combo(quant, {"Quantize 1/16", "Quantize 1/32"}, {548, 402, 140, 30}, [this] { proc.grid = quant.getSelectedId() == 2 ? 32 : 16; });
        combo(kits, {}, {696, 402, 190, 30}, [this] { if (kits.getSelectedId() > 0) proc.kit = kits.getSelectedId() - 1; });
        button(load, "LOAD WAV", blue, {894, 400, 92, 34}, [this] { chooseLoop(); });

        slider(amount, p.amount, 0, 1, {76, 446, 170, 24}); slider(duck, p.duck, 0, 1, {320, 446, 170, 24});
        slider(volume, p.volume, 0, 1, {570, 446, 170, 24}); slider(bpm, p.bpm, 60, 200, {814, 446, 170, 24});
        for (int i = 0; i < 4; ++i) {
            auto* b = freezeBar.add(new juce::TextButton(juce::String(i + 1)));
            button(*b, b->getButtonText(), steel, {114 + i * 46, 474, 42, 28}, [this, i] { proc.freezeBars = proc.freezeBars ^ (1 << i); });
            auto* l = freezeLane.add(new juce::TextButton(ui::kLaneName[i]));
            button(*l, l->getButtonText(), steel, {436 + i * 72, 474, 68, 28}, [this, i] { proc.freezeLanes = proc.freezeLanes ^ (1 << i); });
            b->setColour(juce::TextButton::buttonOnColourId, ui::kLane[1].darker(0.2f)); l->setColour(juce::TextButton::buttonOnColourId, ui::kLane[1].darker(0.2f));
        }
        status.setJustificationType(juce::Justification::centredLeft); status.setColour(juce::Label::textColourId, juce::Colour(0xffffe14d));
        status.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        board.addAndMakeVisible(status); status.setBounds(14, 516, 660, 30);
        { juce::StringArray names; for (const auto& g : grooves()) names.add(g.name);
          combo(groove, names, {690, 516, 296, 30}, [this] { if (groove.getSelectedId() > 0) proc.loadGroove(groove.getSelectedId() - 1); });
          groove.setTextWhenNothingSelected("FACTORY GROOVES..."); }
        status.setText("Play the arrows with the keyboard, mouse or MIDI C5-F5", juce::dontSendNotification);

        setWantsKeyboardFocus(true);
        for (auto* child : board.getChildren()) child->setWantsKeyboardFocus(false);
        setResizable(true, true); setResizeLimits(800, 576, 1500, 1080); getConstrainer()->setFixedAspectRatio(double(W) / H);
        setSize(W, H);
        refresh(); startTimerHz(30);
    }
    ~ChopEditor() override { setLookAndFeel(nullptr); }
    void resized() override { board.setTransform(juce::AffineTransform::scale(float(getWidth()) / W, float(getHeight()) / H)); }
    bool keyPressed(const juce::KeyPress& key) override {
        const int codes[4] = {juce::KeyPress::leftKey, juce::KeyPress::downKey, juce::KeyPress::upKey, juce::KeyPress::rightKey};
        for (int i = 0; i < 4; ++i) if (key.getKeyCode() == codes[i]) {
            if (!down[i]) { down[i] = true; proc.hit(i); }      // no auto-repeat
            return true;
        }
        return false;
    }
    bool keyStateChanged(bool) override {
        const int codes[4] = {juce::KeyPress::leftKey, juce::KeyPress::downKey, juce::KeyPress::upKey, juce::KeyPress::rightKey};
        for (int i = 0; i < 4; ++i) if (down[i] && !juce::KeyPress::isKeyCurrentlyDown(codes[i])) down[i] = false;
        return false;
    }

private:
    void button(juce::TextButton& b, const juce::String& text, juce::Colour colour, juce::Rectangle<int> at, std::function<void()> action) {
        b.setButtonText(text); b.setColour(juce::TextButton::buttonColourId, colour); b.onClick = [this, action] { action(); refresh(); };
        board.addAndMakeVisible(b); b.setBounds(at);
    }
    void toggle(juce::TextButton& b, const juce::String& text, std::atomic<bool>& value, juce::Rectangle<int> at) {
        button(b, text, juce::Colour(0xff4a5078), at, [&value] { value = !value.load(); });
        b.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffd81b78));
    }
    void combo(juce::ComboBox& c, juce::StringArray items, juce::Rectangle<int> at, std::function<void()> change) {
        c.addItemList(items, 1); c.onChange = [this, change] { change(); refresh(); }; board.addAndMakeVisible(c); c.setBounds(at);
    }
    void slider(juce::Slider& s, std::atomic<float>& value, double lo, double hi, juce::Rectangle<int> at) {
        s.setSliderStyle(juce::Slider::LinearHorizontal); s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(lo, hi, hi > 2 ? 0.1 : 0.01); s.setValue(value.load(), juce::dontSendNotification);
        s.setPopupDisplayEnabled(true, false, &board);
        s.onValueChange = [&s, &value] { value = float(s.getValue()); };
        board.addAndMakeVisible(s); s.setBounds(at);
    }
    void refresh() {
        juce::StringArray names;
        { const juce::SpinLock::ScopedLockType sl(proc.lock);
          for (int i = 0; i < int(proc.kits.size()); ++i) names.add(proc.kits[size_t(i)] ? juce::String(juce::CharPointer_UTF8(proc.kits[size_t(i)]->name.c_str())) : "Your loop " + juce::String(i - kFactoryKits + 1) + " (empty)"); }
        kits.clear(juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i) { kits.addItem(names[i], i + 1); if (i >= kFactoryKits && names[i].endsWith("(empty)")) kits.setItemEnabled(i + 1, false); }
        kits.setSelectedId(proc.kit + 1, juce::dontSendNotification);
        bars.setSelectedId(proc.bars == 4 ? 3 : int(proc.bars), juce::dontSendNotification);
        quant.setSelectedId(proc.grid == 32 ? 2 : 1, juce::dontSendNotification);
        sync.setToggleState(proc.sync, juce::dontSendNotification); choke.setToggleState(proc.choke, juce::dontSendNotification);
        gate.setToggleState(proc.gate, juce::dontSendNotification); midiOut.setToggleState(proc.midiOut, juce::dontSendNotification);
        for (int i = 0; i < 4; ++i) { freezeBar[i]->setToggleState((proc.freezeBars >> i) & 1, juce::dontSendNotification); freezeLane[i]->setToggleState((proc.freezeLanes >> i) & 1, juce::dontSendNotification); }
        play.setButtonText(proc.playing ? "STOP" : "PLAY");
        grid.repaint(); wave.repaint();
    }
    void chooseLoop() {
        chooser = std::make_unique<juce::FileChooser>("Choose a drum loop", juce::File(), "*.wav;*.aif;*.aiff");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            const auto file = fc.getResult(); if (file == juce::File()) return;
            int slot = -1;
            for (int i = 0; i < kUserKits && slot < 0; ++i) if (proc.paths[size_t(i)].isEmpty()) slot = i;
            if (slot < 0) slot = juce::jmax(0, proc.kit - kFactoryKits);        // all full: replace the chosen one
            const auto error = proc.loadLoop(slot, file);
            status.setText(error.isEmpty() ? "Loaded and sliced: " + file.getFileName() + "  (check the arrows, right-click to change)" : error, juce::dontSendNotification);
            refresh();
        });
    }
    void timerCallback() override {
        for (auto* a : arrows) a->tick();
        const int state = proc.recState;
        if (state == 1) status.setText("GET READY... " + juce::String(proc.countLeft.load()), juce::dontSendNotification);
        if (state == 2) status.setText("RECORDING  -  play the arrows, then press STOP", juce::dontSendNotification);
        if (state != shownState) { shownState = state; if (state == 0) status.setText({}, juce::dontSendNotification); rec.setButtonText(state == 0 ? "REC" : "STOP REC"); refresh(); }
        if (proc.sync && proc.playing && proc.position < 0 && state == 0) status.setText("Waiting for FL Studio: press play there, or turn HOST SYNC off", juce::dontSendNotification);
        else if (status.getText().startsWith("Waiting")) status.setText({}, juce::dontSendNotification);
        board.repaint(630, 8, 160, 52); grid.repaint();
    }

    ChopProcessor& proc;
    ui::Look look;
    Board board;
    juce::OwnedArray<ui::Arrow> arrows;
    ui::Grid grid;
    ui::Wave wave;
    ui::DragButton drag, dragSplit;
    juce::TextButton rec, play, beat, magicButton, undo, redo, sync, choke, gate, midiOut, load;
    juce::OwnedArray<juce::TextButton> freezeBar, freezeLane;
    juce::ComboBox bars, quant, kits; juce::ComboBox groove;
    juce::Slider amount, duck, volume, bpm;
    juce::Label status;
    juce::TooltipWindow tips{this, 700};
    std::unique_ptr<juce::FileChooser> chooser;
    bool down[4] = {false, false, false, false};
    int shownState = 0;
};
