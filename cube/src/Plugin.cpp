// MSX CubeMIDI - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include <bitset>
#include "../../msx/Ui.h"
#include "Presets.h"
#include "Synth.h"

inline const msx::Spec& cubeSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "CubeMIDI", true, {}, {"Phonk & Trap", "Hyperpop & EDM", "Cosmic", "R&B", "Breaks & DnB"}, {} };
        for (auto& p : cube::params()) s.params.push_back({p.id, p.name, p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : cube::factory()) s.factory.push_back({p.category, p.name, p.set});
        return s;
    }();
    return spec;
}

class CubeProcessor : public msx::Processor, private juce::Timer {
public:
    std::atomic<bool> play { false };
    std::atomic<float> playBeat { -1 };
    std::atomic<double> hostBpm { 130 };
    int rolls = 0;                                               // how many times the pattern was rebuilt (message thread)

    CubeProcessor() : msx::Processor(cubeSpec()) { sync(); startTimerHz(30); }
    ~CubeProcessor() override { stopTimer(); }

    cube::Values values() const { cube::Values v; for (int i = 0; i < cube::kNumParams; ++i) v[size_t(i)] = value(i); return v; }
    cube::Settings settings() const { return cube::settingsFor(values()); }
    cube::Notes pattern() const { const juce::ScopedLock l(notesLock); return notes; }
    uint32_t lockedBars() const { return locked; }
    void toggleLock(int bar) { locked ^= 1u << bar; }

    // rebuild when a generator control moved
    void sync() {
        const auto sig = signature();
        if (sig == last) return;
        last = sig;
        setNotes(cube::generate(settings(), pattern(), locked));
        remember(); ++rolls;
    }
    void newPattern() {
        int seed = juce::Random::getSystemRandom().nextInt(10000);
        if (seed == int(value(cube::Seed))) seed = (seed + 1) % 10000;
        undo.beginNewTransaction(); setParam(cube::Seed, float(seed)); sync();
    }
    void mutateNow() { setNotes(cube::mutate(settings(), pattern(), uint32_t(juce::Random::getSystemRandom().nextInt()), locked)); remember(); ++rolls; }
    void commit(cube::Notes n) { cube::tidy(n, float(settings().bars * 4)); setNotes(std::move(n)); remember(); }
    void step(int delta) {                                       // pattern history
        const int to = at + delta;
        if (to < 0 || to >= int(history.size())) return;
        at = to; const auto& h = history[size_t(at)];
        for (int i = cube::Inst; i <= cube::Seed; ++i) setParam(i, h.values[size_t(i)]);
        last = signature(); setNotes(cube::unpack(h.notes)); ++rolls;
    }
    bool canStep(int delta) const { return at + delta >= 0 && at + delta < int(history.size()); }

    juce::File writeMidi() const {
        const auto s = settings();
        juce::MidiMessageSequence track;
        track.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / hostBpm.load())), 0);
        for (auto& e : cube::events(s, pattern())) track.addEvent(juce::MidiMessage(e.status, e.d1, e.d2), e.beat * 960);
        track.addEvent(juce::MidiMessage::endOfTrack(), s.bars * 4 * 960);
        track.updateMatchedPairs();
        juce::MidiFile midi; midi.setTicksPerQuarterNote(960); midi.addTrack(track);
        auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("MSX CubeMIDI")
                        .getNonexistentChildFile("CubeMIDI " + juce::File::createLegalFileName(presetName) + " " + juce::String(int(s.seed)), ".mid", false);
        file.getParentDirectory().createDirectory();
        juce::FileOutputStream out(file);
        return out.openedOk() && midi.writeTo(out) ? file : juce::File();
    }

    void prepareToPlay(double rate, int) override { sr = rate; synth.prepare(rate); next = -1; held.reset(); sent.reset(); }
    bool producesMidi() const override { return true; }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        double bpm = hostBpm.load(), ppq = 0; bool hostPlays = false;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) { hostPlays = true; ppq = *q; }
        }
        if (bpm < 20) bpm = 130;
        hostBpm = bpm;
        synth.set(int(value(cube::Sound) + 0.5f), value(cube::Reverb), value(cube::Volume));
        const bool preview = value(cube::Preview) >= 0.5f, out = value(cube::MidiOut) >= 0.5f;
        const double perSample = bpm / (60 * sr);

        juce::MidiBuffer keys; keys.swapWith(midi);
        juce::MidiBuffer seq;
        auto stopAll = [&] {
            for (int n = 0; n < 128; ++n) if (held[size_t(n)]) seq.addEvent(juce::MidiMessage::noteOff(1, n), 0);
            seq.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0); seq.addEvent(juce::MidiMessage::controllerEvent(1, 65, 0), 0);
            held.reset(); flush = true;
        };
        {
            const juce::SpinLock::ScopedTryLockType l(clipLock);
            const bool running = (hostPlays || play.load()) && l.isLocked();
            if (l.isLocked() && version != seen) { seen = version; if (next >= 0) stopAll(); }
            if (!running) { if (next >= 0 && l.isLocked()) stopAll(); if (l.isLocked()) next = -1; playBeat = -1; }
            else if (length > 0) {
                double pos;
                if (hostPlays) {
                    pos = std::fmod(std::max(0.0, ppq), length);
                    if (next >= 0 && std::fabs(pos - next) < 0.02) pos = next; else if (next >= 0) stopAll();
                } else pos = next < 0 ? 0 : next;
                for (int done = 0; done < total;) {
                    const double end = pos + (total - done) * perSample, stop = std::min(end, length);
                    for (auto& e : clip) if (e.beat >= pos && e.beat < stop) {
                        const int when = juce::jlimit(0, total - 1, done + int((e.beat - pos) / perSample));
                        seq.addEvent(juce::MidiMessage(e.status, e.d1, e.d2), when);
                        if (e.status == 0x90) held.set(e.d1); else if (e.status == 0x80) held.reset(e.d1);
                    }
                    if (end < length) { pos = end; break; }
                    done += juce::jmax(1, int((length - pos) / perSample)); pos = 0;
                }
                next = pos; playBeat = float(pos);
            }
        }
        if (flush || !preview) { synth.allOff(); flush = false; }

        // preview: keys played by hand always sound, the sequence only when preview is on
        juce::MidiBuffer heard;
        if (preview) heard.addEvents(seq, 0, total, 0);
        heard.addEvents(keys, 0, total, 0);
        float* left = buffer.getWritePointer(0); float* right = buffer.getWritePointer(1);
        auto it = heard.begin();
        for (int i = 0; i < total; ++i) {
            for (; it != heard.end() && (*it).samplePosition <= i; ++it) {
                const auto m = (*it).getMessage();
                if (m.isNoteOn()) synth.noteOn(m.getNoteNumber(), m.getVelocity());
                else if (m.isNoteOff()) synth.noteOff(m.getNoteNumber());
                else if (m.isAllNotesOff() || m.isAllSoundOff()) synth.allOff();
            }
            const auto s = synth.tick(); left[i] = s.l; right[i] = s.r;
        }

        if (out) {
            midi.addEvents(seq, 0, total, 0);
            for (const auto meta : seq) { const auto m = meta.getMessage(); if (m.isNoteOn()) sent.set(size_t(m.getNoteNumber())); else if (m.isNoteOff()) sent.reset(size_t(m.getNoteNumber())); }
        } else if (sent.any()) {                                 // switched off mid-note: release what the DAW still holds
            for (int n = 0; n < 128; ++n) if (sent[size_t(n)]) midi.addEvent(juce::MidiMessage::noteOff(1, n), 0);
            sent.reset();
        }
    }
    void audition(const msx::Entry&) override { sync(); play = true; }

    void getStateInformation(juce::MemoryBlock& dest) override {
        state.state.setProperty("notes", juce::String(cube::pack(pattern())), nullptr);
        state.state.setProperty("locked", int(locked), nullptr);
        msx::Processor::getStateInformation(dest);
    }
    void setStateInformation(const void* data, int size) override {
        msx::Processor::setStateInformation(data, size);
        if (!state.state.hasProperty("notes")) return;
        locked = uint32_t(int(state.state.getProperty("locked", 0)));
        last = signature();
        setNotes(cube::unpack(state.state.getProperty("notes").toString().toStdString()));
        history.clear(); at = -1; remember();
    }
    juce::AudioProcessorEditor* createEditor() override;

private:
    struct Snapshot { cube::Values values; std::string notes; };
    void timerCallback() override { sync(); }
    std::string signature() const { std::string s; for (int i = cube::Inst; i <= cube::Seed; ++i) s += std::to_string(juce::roundToInt(value(i) * 100)) + ","; return s; }
    void setParam(int i, float v) { if (auto* p = state.getParameter(spec.params[size_t(i)].id)) p->setValueNotifyingHost(p->convertTo0to1(v)); }
    void setNotes(cube::Notes n) {
        const auto s = settings();
        auto ev = cube::events(s, n);
        { const juce::ScopedLock l(notesLock); notes = std::move(n); }
        const juce::SpinLock::ScopedLockType l(clipLock);
        clip.swap(ev); length = s.bars * 4.0; ++version;
    }
    void remember() {
        const auto packed = cube::pack(notes);
        if (at >= 0 && history[size_t(at)].notes == packed) { history[size_t(at)].values = values(); return; }
        history.resize(size_t(at + 1));
        history.push_back({values(), packed});
        if (history.size() > 60) history.erase(history.begin());
        at = int(history.size()) - 1;
    }

    juce::CriticalSection notesLock;
    cube::Notes notes; uint32_t locked = 0; std::string last;
    std::vector<Snapshot> history; int at = -1;
    juce::SpinLock clipLock; std::vector<cube::Event> clip; double length = 16; int version = 0;
    // audio thread
    cube::Voices synth; double sr = 44100, next = -1; int seen = 0; bool flush = false;
    std::bitset<128> held, sent;
};

namespace ui {
using juce::Colour;
const Colour kCyan(0xff4de8ff), kViolet(0xffa98bff), kSilver(0xffc9cdea), kPink(0xffff77c8);
inline msx::Theme cubeTheme() { return {Colour(0xff17113a), Colour(0xff2f2772), Colour(0xffeef0ff), Colour(0xff4de8ff)}; }

// a little cube that tumbles a quarter turn every time a pattern is made
struct Cube : juce::Component {
    float ax = -0.5f, ay = 0.7f, tx = -0.5f, ty = 0.7f, t = 0; int turns = 0;
    void roll() { (turns++ & 1 ? tx : ty) += juce::MathConstants<float>::halfPi; }
    void update() { ax += (tx - ax) * 0.18f; ay += (ty - ay) * 0.18f; t += 0.05f; repaint(); }
    void paint(juce::Graphics& g) override {
        const auto c = getLocalBounds().toFloat().getCentre().translated(0, std::sin(t) * 3);
        const float size = float(juce::jmin(getWidth(), getHeight())) * 0.22f;
        const float cx = std::cos(ax), sx = std::sin(ax), cy = std::cos(ay + std::sin(t * 0.7f) * 0.06f), sy = std::sin(ay + std::sin(t * 0.7f) * 0.06f);
        struct P { float x, y, z; };
        P v[8];
        for (int i = 0; i < 8; ++i) {
            const float x = i & 1 ? 1.0f : -1.0f, y = i & 2 ? 1.0f : -1.0f, z = i & 4 ? 1.0f : -1.0f;
            const float x1 = x * cy + z * sy, z1 = -x * sy + z * cy, y1 = y * cx - z1 * sx, z2 = y * sx + z1 * cx;
            const float k = 4.5f / (4.5f - z2);
            v[i] = {c.x + x1 * size * k, c.y + y1 * size * k, z2};
        }
        static const int face[6][4] = {{0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3}};
        std::array<int, 6> order {0,1,2,3,4,5};
        auto depth = [&](int f) { float d = 0; for (int k = 0; k < 4; ++k) d += v[face[f][k]].z; return d; };
        std::sort(order.begin(), order.end(), [&](int a, int b) { return depth(a) < depth(b); });
        g.setColour(Colour(0x50000000)); g.fillEllipse(c.x - size * 1.4f, float(getHeight()) - 24, size * 2.8f, 14);
        for (int f : order) {
            juce::Path p; p.startNewSubPath(v[face[f][0]].x, v[face[f][0]].y);
            for (int k = 1; k < 4; ++k) p.lineTo(v[face[f][k]].x, v[face[f][k]].y);
            p.closeSubPath();
            const float light = juce::jlimit(0.0f, 1.0f, depth(f) / 8 + 0.55f);
            const auto base = f < 2 ? kViolet : f < 4 ? kCyan : Colour(0xff6a5cff);
            const auto box = p.getBounds();
            g.setGradientFill({base.brighter(0.5f * light).withMultipliedBrightness(0.5f + 0.5f * light), box.getTopLeft(), base.darker(0.8f - 0.5f * light), box.getBottomRight(), false});
            g.fillPath(p);
            g.setColour(juce::Colours::white.withAlpha(0.35f + 0.4f * light)); g.strokePath(p, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
};

struct Roll : juce::Component {
    CubeProcessor& proc;
    cube::Notes notes; int drag = -1; cube::Note origin {}; bool moved = false; int lo = 48, hi = 84;
    static constexpr int kKeys = 40, kHead = 24;
    explicit Roll(CubeProcessor& p) : proc(p) {}
    float length() const { return float(proc.settings().bars * 4); }
    float gridW() const { return float(getWidth() - kKeys - 4); }
    float rowH() const { return float(getHeight() - kHead - 4) / float(hi - lo + 1); }
    float xOf(float beat) const { return kKeys + beat / length() * gridW(); }
    float yOf(int pitch) const { return kHead + float(hi - pitch) * rowH(); }
    juce::Rectangle<float> box(const cube::Note& n) const { return {xOf(n.start), yOf(n.pitch), juce::jmax(4.0f, n.len / length() * gridW() - 1), rowH() - 1}; }
    void update() {
        if (drag >= 0) return;
        notes = proc.pattern();
        int a = 127, b = 0; for (auto& n : notes) { a = juce::jmin(a, n.pitch); b = juce::jmax(b, n.pitch); }
        if (b < a) { a = 60; b = 72; }
        const int pad = juce::jmax(3, (24 - (b - a)) / 2);
        lo = a - pad; hi = b + pad;
        repaint();
    }
    int hitNote(juce::Point<float> p) const { for (int i = int(notes.size()) - 1; i >= 0; --i) if (box(notes[size_t(i)]).expanded(1).contains(p)) return i; return -1; }
    int pitchAt(float y) const { return hi - int(std::floor((y - kHead) / rowH())); }
    void mouseDown(const juce::MouseEvent& e) override {
        drag = -1; moved = false;
        if (e.y < kHead) { if (e.x > kKeys) { proc.toggleLock(juce::jlimit(0, proc.settings().bars - 1, int((e.x - kKeys) / gridW() * proc.settings().bars))); repaint(); } return; }
        const int i = hitNote(e.position);
        if (i >= 0 && e.mods.isPopupMenu()) { notes.erase(notes.begin() + i); proc.commit(notes); update(); return; }
        if (i >= 0) { drag = i; origin = notes[size_t(i)]; }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (drag < 0 || e.getDistanceFromDragStart() < 3) return;
        moved = true;
        auto& n = notes[size_t(drag)];
        float shift = float(e.getDistanceFromDragStartX()) / gridW() * length();
        if (!e.mods.isShiftDown()) shift = std::round(shift * 4) / 4;
        n.start = juce::jlimit(0.0f, length() - 0.1f, origin.start + shift);
        n.pitch = juce::jlimit(24, 103, origin.pitch - juce::roundToInt(float(e.getDistanceFromDragStartY()) / rowH()));
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override { if (drag >= 0 && moved) { drag = -1; proc.commit(notes); update(); } drag = -1; }
    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.y < kHead || e.x <= kKeys || e.mods.isPopupMenu()) return;
        const int i = hitNote(e.position);
        if (i >= 0) notes.erase(notes.begin() + i);
        else notes.push_back({juce::jlimit(0.0f, length() - 0.25f, std::floor((e.x - kKeys) / gridW() * length() * 4) / 4), 0.25f, juce::jlimit(24, 103, pitchAt(float(e.y))), 96, false});
        drag = -1; proc.commit(notes); update();
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(Colour(0xff0d0a26)); g.fillRoundedRectangle(r, 10);
        const auto s = proc.settings();
        static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        for (int p = lo; p <= hi; ++p) {
            const float y = yOf(p); const int pc = p % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            if (cube::inScale(s, p)) { g.setColour((pc == s.key ? kViolet : kSilver).withAlpha(pc == s.key ? 0.16f : 0.06f)); g.fillRect(float(kKeys), y, gridW(), rowH() - 0.5f); }
            g.setColour(black ? Colour(0xff2a2450) : kSilver); g.fillRect(3.0f, y, float(kKeys - 8), rowH() - 1);
            if (pc == 0) { g.setColour(Colour(0xff17113a)); g.setFont(10.0f); g.drawText(names[pc] + juce::String(p / 12), 4, int(y) - 2, kKeys - 12, int(rowH()) + 4, juce::Justification::centredRight); }
        }
        for (int i = 0; i <= s.bars * 16; ++i) {
            if (s.bars == 8 && i % 2) continue;
            g.setColour(kSilver.withAlpha(i % 16 == 0 ? 0.4f : i % 4 == 0 ? 0.16f : 0.05f));
            g.drawVerticalLine(int(xOf(i * 0.25f)), float(kHead), r.getBottom() - 4);
        }
        for (int bar = 0; bar < s.bars; ++bar) {
            const bool on = proc.lockedBars() >> bar & 1;
            const juce::Rectangle<float> h(xOf(bar * 4.0f) + 1, 3, gridW() / float(s.bars) - 2, kHead - 6.0f);
            g.setColour(on ? kPink.withAlpha(0.55f) : kSilver.withAlpha(0.12f)); g.fillRoundedRectangle(h, 5);
            if (on) { g.setColour(kPink.withAlpha(0.08f)); g.fillRect(h.getX(), float(kHead), h.getWidth(), r.getHeight() - kHead - 4); }
            g.setColour(juce::Colours::white); g.setFont(11.0f);
            g.drawText(msx::u8("такт ") + juce::String(bar + 1) + (on ? msx::u8(" · LOCK") : juce::String()), h, juce::Justification::centred);
        }
        for (auto& n : notes) {
            const auto b = box(n);
            const auto colour = kViolet.interpolatedWith(kCyan, float(n.vel) / 127.0f);
            g.setColour(colour.withAlpha(0.25f)); g.fillRoundedRectangle(b.expanded(2), 4);
            g.setGradientFill({colour.brighter(0.4f), 0, b.getY(), colour.darker(0.3f), 0, b.getBottom(), false}); g.fillRoundedRectangle(b, 3);
            if (n.slide) { g.setColour(juce::Colours::white); g.fillEllipse(b.getX() + 2, b.getCentreY() - 2, 4, 4); }
        }
        const float at = proc.playBeat.load();
        if (at >= 0) { g.setColour(juce::Colours::white); g.fillRect(xOf(at), float(kHead), 2.0f, r.getHeight() - kHead - 4); }
    }
};

struct DragMidi : juce::TextButton {
    CubeProcessor& proc; bool started = false;
    explicit DragMidi(CubeProcessor& p) : juce::TextButton(msx::u8("⇲  ПЕРЕТАЩИ MIDI В FL")), proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void mouseDown(const juce::MouseEvent& e) override { started = false; juce::TextButton::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (started || e.getDistanceFromDragStart() < 6) return;
        started = true;
        const auto file = proc.writeMidi();
        if (file.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this);
    }
};

struct Page : msx::Page {
    CubeProcessor& cp; Cube cubeView; Roll roll; DragMidi drag;
    juce::TextButton* playButton = nullptr; juce::TextButton* back = nullptr; juce::TextButton* forward = nullptr;
    int seenRolls = 0; float lastBeat = 0;
    static constexpr int kW = 1100, kH = 700;
    explicit Page(CubeProcessor& p) : msx::Page(p, cubeTheme(), kW, kH), cp(p), roll(p), drag(p) {
        using namespace cube;
        const int combos[6] = {Inst, Style, Key, Mode, Part, Bars}, widths[6] = {150, 190, 80, 250, 250, 90};
        for (int i = 0, x = 14; i < 6; x += widths[i++] + 12) control(combos[i], {x, 112, widths[i], 32}, kCyan);
        addAndMakeVisible(roll); roll.setBounds(14, 156, 846, 372);
        addAndMakeVisible(cubeView); cubeView.setBounds(874, 150, 212, 192); cubeView.setInterceptsMouseClicks(false, false);
        button(msx::u8("СГЕНЕРИРОВАТЬ"), {874, 346, 212, 56}, [this] { cp.newPattern(); })->setColour(juce::TextButton::buttonColourId, kCyan);
        button("Mutate", {874, 410, 212, 34}, [this] { cp.mutateNow(); });
        back = button(msx::u8("◀ Назад"), {874, 452, 102, 30}, [this] { cp.step(-1); });
        forward = button(msx::u8("Вперёд ▶"), {984, 452, 102, 30}, [this] { cp.step(1); });
        playButton = button(msx::u8("▶ Играть"), {874, 490, 212, 38}, [this] { cp.play = !cp.play.load(); });
        const int knobIds[4] = {Density, Complexity, Swing, Humanize};
        for (int i = 0; i < 4; ++i) control(knobIds[i], {24 + i * 94, 552, 88, 100}, i < 2 ? kCyan : kViolet);
        control(Glide, {412, 562, 110, 28}, kPink);
        control(Sound, {536, 578, 170, 30}, kCyan);
        control(Reverb, {716, 552, 80, 100}, kViolet); control(Volume, {800, 552, 80, 100}, kSilver);
        control(Preview, {536, 624, 170, 26}, kCyan); control(MidiOut, {412, 624, 110, 26}, kCyan);
        addAndMakeVisible(drag); drag.setBounds(894, 562, 192, 84);
        browser.toFront(false); about.toFront(false);
        seenRolls = cp.rolls; roll.update();
    }
    void tick() override {
        msx::Page::tick();
        cp.sync();
        if (cp.rolls != seenRolls) { seenRolls = cp.rolls; cubeView.roll(); }
        cubeView.update(); roll.update();
        const bool playing = cp.play.load();
        playButton->setButtonText(msx::u8(playing ? "■ Стоп" : "▶ Играть")); playButton->setToggleState(playing, juce::dontSendNotification);
        back->setEnabled(cp.canStep(-1)); forward->setEnabled(cp.canStep(1));
    }
    void paint(juce::Graphics& g) override {
        g.setGradientFill({Colour(0xff3a2f8f), 200, 0, Colour(0xff0f0a2a), 900, float(kH), false}); g.fillAll();
        paintBar(g);
        auto panel = [&](juce::Rectangle<float> r) {                    // glossy bevelled plate
            g.setGradientFill({Colour(0xff4a3fa8), 0, r.getY(), Colour(0xff241d5c), 0, r.getBottom(), false}); g.fillRoundedRectangle(r, 16);
            g.setColour(juce::Colours::white.withAlpha(0.07f)); g.fillRoundedRectangle(r.reduced(4).withHeight(juce::jmin(26.0f, r.getHeight() * 0.3f)), 11);
            g.setColour(kSilver.withAlpha(0.6f)); g.drawRoundedRectangle(r.reduced(1), 15, 2);
        };
        panel({8, 540, 522 + 360, 150}); panel({884, 540, 208, 150});
        g.setFont(juce::Font(juce::FontOptions(46.0f, juce::Font::bold)));
        g.setColour(Colour(0x80000000)); g.drawText("CubeMIDI", 19, 37, 300, 52, juce::Justification::centredLeft);
        g.setGradientFill({juce::Colours::white, 0, 40, kSilver.darker(0.3f), 0, 86, false}); g.drawText("CubeMIDI", 16, 34, 300, 52, juce::Justification::centredLeft);
        g.setColour(cubeTheme().text.withAlpha(0.7f)); g.setFont(13.0f);
        g.drawText(msx::u8("Двойной клик: добавить или убрать ноту · тащи: переместить · клик по такту: заморозить"), 300, 52, 786, 20, juce::Justification::centredRight);
        const char* labels[6] = {"ИНСТРУМЕНТ", "ЖАНР", "ТОНИКА", "ЛАД", "РОЛЬ ПАРТИИ", "ТАКТОВ"};
        const int widths[6] = {150, 190, 80, 250, 250, 90};
        g.setColour(kCyan); g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        for (int i = 0, x = 14; i < 6; x += widths[i++] + 12) g.drawText(msx::u8(labels[i]), x + 4, 94, widths[i], 16, juce::Justification::centredLeft);
    }
};
}

juce::AudioProcessorEditor* CubeProcessor::createEditor() {
    return new msx::Editor(*this, ui::cubeTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CubeProcessor(); }
