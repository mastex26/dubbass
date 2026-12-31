#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

using namespace chop;
constexpr int kFactoryKits = 3, kUserKits = 4;

class ChopProcessor : public juce::AudioProcessor {
public:
    // Everything below `lock` is shared between the window and the audio thread.
    juce::SpinLock lock;
    std::array<std::shared_ptr<Kit>, kFactoryKits + kUserKits> kits;
    std::array<juce::String, kUserKits> paths;
    Pattern pattern;
    std::atomic<int> kit{0}, bars{1}, freezeBars{0}, freezeLanes{0}, grid{16};
    std::atomic<bool> sync{true}, playing{false}, choke{true}, gate{false}, midiOut{false};
    std::atomic<float> bpm{96.0f}, volume{0.85f}, duck{0.5f}, amount{0.6f};
    // for the window
    std::atomic<int> recState{0};              // 0 idle, 1 count-in, 2 recording
    std::atomic<int> countLeft{0};
    std::array<std::atomic<int>, kLanes> flash{};
    std::atomic<double> position{-1.0}, hostBpm{0.0};

    ChopProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
        for (int i = 0; i < kFactoryKits; ++i) kits[size_t(i)] = makeKit(i);
        autoBeat(pattern, 1, 0, 0);
    }

    // ---- editing (window thread)
    struct State { Pattern pattern; int bars; };
    std::vector<State> undoStack, redoStack;
    uint32_t seed = 2;
    Pattern snapshot() { const juce::SpinLock::ScopedLockType sl(lock); return pattern; }
    void commit(const Pattern& next) {
        undoStack.push_back({snapshot(), bars.load()}); if (undoStack.size() > 64) undoStack.erase(undoStack.begin());
        redoStack.clear(); replace(next);
    }
    void replace(Pattern next) { bars = next.bars; const juce::SpinLock::ScopedLockType sl(lock); std::swap(pattern, next); }
    void loadGroove(int i) {
        const auto& g = grooves()[size_t(i)];
        commit(groovePattern(g)); kit = g.kit; bpm = float(g.bpm);
    }
    bool history(bool back) {
        auto& from = back ? undoStack : redoStack; auto& to = back ? redoStack : undoStack;
        if (from.empty()) return false;
        to.push_back({snapshot(), bars.load()}); replace(from.back().pattern); from.pop_back(); return true;
    }
    Pattern resized() {                                   // the loop at the chosen number of bars
        auto p = snapshot(); const int target = bars.load(); if (p.bars == target) return p;
        auto stretch = [&](const std::vector<Event>& in) {
            std::vector<Event> out;
            for (int bar = 0; bar < target; ++bar) for (auto e : in) if (int(e.beat / 4) == bar % p.bars) { e.beat = bar * 4.0 + std::fmod(e.beat, 4.0); out.push_back(e); }
            return out;
        };
        Pattern n; n.bars = target; n.base = stretch(p.base); n.events = stretch(p.events); return n;
    }
    void doAutoBeat() { auto p = resized(); autoBeat(p, seed++, freezeBars, freezeLanes); commit(p); }
    void doMagic() { auto p = resized(); magic(p, seed++, freezeBars, freezeLanes, amount); commit(p); }
    void setBars(int n) { bars = n; commit(resized()); }

    juce::String loadLoop(int slot, const juce::File& file) {
        juce::AudioFormatManager formats; formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (!reader) return "Cannot read this file (use WAV or AIFF)";
        if (reader->lengthInSamples < 256 || reader->lengthInSamples > juce::int64(reader->sampleRate * 40)) return "The loop must be shorter than 40 seconds";
        const int n = int(reader->lengthInSamples);
        juce::AudioBuffer<float> buffer(2, n); reader->read(&buffer, 0, n, 0, true, true);
        auto k = std::make_shared<Kit>(); k->rate = reader->sampleRate; k->name = file.getFileNameWithoutExtension().toStdString();
        k->left.assign(buffer.getReadPointer(0), buffer.getReadPointer(0) + n);
        k->right.assign(buffer.getReadPointer(1), buffer.getReadPointer(1) + n);
        conditionLoop(*k); autoSlice(*k);
        paths[size_t(slot)] = file.getFullPathName();
        setKit(kFactoryKits + slot, k);
        return {};
    }
    void setKit(int index, std::shared_ptr<Kit> k) {
        { const juce::SpinLock::ScopedLockType sl(lock); player.stop(); std::swap(kits[size_t(index)], k); }
        kit = index;                                       // the old kit is freed here, not on the audio thread
    }

    // ---- live hits from the window or the PC keyboard
    void hit(int lane) { const int scope = queueWrite.load(); if (scope - queueRead.load() < 32) { queue[size_t(scope % 32)] = lane; queueWrite = scope + 1; } }
    void record() { if (recState == 0) { recRequest = true; } else stopRecording(); }
    void stopRecording() {
        std::vector<Event> taken; bool had = false;
        { const juce::SpinLock::ScopedLockType sl(lock); had = recState == 2; taken = hits; recState = 0; recRequest = false; }
        if (had && !taken.empty()) { commit(quantise(taken, bars, 4.0 / grid)); playing = true; freeBeat = 0; }
    }

    // ---- audio
    void prepareToPlay(double sampleRate, int) override { player.prepare(sampleRate); offs.clear(); offs.reserve(256); hits.reserve(2048); out.ensureSize(8192); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int n = audio.getNumSamples(); audio.clear();
        double tempo = bpm, hostPos = -1;
        if (auto* head = getPlayHead()) if (auto info = head->getPosition()) {
            if (auto b = info->getBpm()) { hostBpm = *b; if (sync) tempo = *b; }
            if (auto q = info->getPpqPosition()) if (info->getIsPlaying()) hostPos = *q;
        }
        const double bps = juce::jlimit(30.0, 300.0, tempo) / 60.0 / getSampleRate();

        const juce::SpinLock::ScopedLockType sl(lock);        // the window only holds it for microseconds
        auto& current = kits[size_t(kit.load())] ? *kits[size_t(kit.load())] : *kits[0];
        player.options = {choke, gate, volume, duck};
        out.clear();
        if (recRequest.exchange(false)) {
            hits.clear(); recState = 1;
            // with the host running, count in so that recording starts on a bar line
            recClock = (sync && hostPos >= 0) ? hostPos - (std::floor(hostPos / 4) + 2) * 4 : -4.0;
        }
        const bool recording = recState != 0;
        double seqPos = -1;
        if (playing && !recording) seqPos = sync ? hostPos : freeBeat.load();

        struct Hit { int offset; Event e; double length; bool sequenced; };
        std::array<Hit, 256> list; int count = 0;
        auto push = [&](int offset, const Event& e, double length, bool sequenced) { if (count < int(list.size())) list[size_t(count++)] = {offset, e, length, sequenced}; };

        for (const auto meta : midi) {
            const auto m = meta.getMessage(); const int at = juce::jlimit(0, juce::jmax(0, n - 1), meta.samplePosition);
            if (m.isController() && m.getControllerNumber() == 10) livePan = float(juce::jlimit(-1.0, 1.0, (m.getControllerValue() - 64) / 63.0));
            else if (m.isPitchWheel()) liveBend = (m.getPitchWheelValue() - 8192) / 8192.0 * 12.0;
            else if (m.isNoteOn()) { Event e; if (noteToEvent(m.getNoteNumber(), e)) { e.vel = m.getFloatVelocity(); e.pan = livePan; push(at, e, 30.0, false); } }
            else if (m.isNoteOff()) { Event e; if (noteToEvent(m.getNoteNumber(), e)) player.release(e.lane); }
        }
        while (queueRead.load() < queueWrite.load()) { Event e; e.lane = queue[size_t(queueRead % 32)]; push(0, e, 0, false); queueRead = queueRead + 1; }

        if (recording) {
            for (int i = 0; i < count; ++i) if (!list[size_t(i)].sequenced) {
                const double t = recClock + list[size_t(i)].offset * bps;
                if (t > -0.5 / (grid / 4.0) && hits.size() < hits.capacity()) { Event e = list[size_t(i)].e; e.beat = t; hits.push_back(e); }
            }
        }
        if (seqPos >= 0) eventsInBlock(pattern, seqPos, bps, n, [&](const Event& e, int offset) { push(offset, e, e.length / (bps * getSampleRate()), true); });
        std::stable_sort(list.begin(), list.begin() + count, [](const Hit& a, const Hit& b) { return a.offset < b.offset; });

        auto* left = audio.getWritePointer(0); auto* right = audio.getWritePointer(1);
        int done = 0;
        auto renderTo = [&](int end) { if (end > done) { player.render(current, left + done, right + done, end - done, liveBend); done = end; } };
        for (int i = 0; i < count; ++i) {
            const auto& h = list[size_t(i)];
            renderTo(h.offset);
            player.trigger(current, h.e, h.length);
            flash[size_t(h.e.lane)] = flash[size_t(h.e.lane)] + 1;
            if (midiOut && h.sequenced) {
                const int note = eventToNote(h.e);
                out.addEvent(juce::MidiMessage::controllerEvent(1, 10, juce::jlimit(0, 127, juce::roundToInt(64 + h.e.pan * 63))), h.offset);
                out.addEvent(juce::MidiMessage::pitchWheel(1, juce::jlimit(0, 16383, juce::roundToInt(8192 + h.e.pitch / 12.0 * 8192))), h.offset);
                out.addEvent(juce::MidiMessage::noteOn(1, note, h.e.vel), h.offset);
                if (offs.size() < offs.capacity()) offs.push_back({note, h.offset + juce::jmax(1, int(h.e.length / bps) - 2)});
            }
        }
        renderTo(n);
        for (auto it = offs.begin(); it != offs.end();) {
            if (it->second < n) { out.addEvent(juce::MidiMessage::noteOff(1, it->first), juce::jmax(0, it->second)); it = offs.erase(it); }
            else { it->second -= n; ++it; }
        }

        if (recording) {
            if (recClock < 0) {                               // metronome: the last four beats before the start
                const double first = std::ceil(recClock - 1e-9);
                for (double beat = first; beat < 0 && beat < recClock + n * bps; beat += 1) if (beat >= -4) { clickLeft = int(0.03 * getSampleRate()); clickHigh = beat == -4; clickStart = int((beat - recClock) / bps); }
                countLeft = juce::jlimit(0, 4, int(std::ceil(-recClock)));
            }
            recClock += n * bps;
            if (recClock >= 0) recState = 2;
        }
        for (int i = clickStart; i < n && clickLeft > 0; ++i, --clickLeft) {
            const float c = float(0.35 * std::sin(clickLeft * (clickHigh ? 0.25 : 0.16)) * clickLeft / (0.03 * getSampleRate()));
            left[i] += c; right[i] += c;
        }
        clickStart = 0;
        for (int i = 0; i < n; ++i) { if (std::fabs(left[i]) > 0.98f) left[i] = std::copysign(0.98f, left[i]); if (std::fabs(right[i]) > 0.98f) right[i] = std::copysign(0.98f, right[i]); }

        position = recording ? (recState == 2 ? std::fmod(recClock, pattern.beats()) : -1.0) : seqPos >= 0 ? std::fmod(seqPos, pattern.beats()) : -1.0;
        if (playing && !sync && !recording) freeBeat = freeBeat + n * bps;
        midi.swapWith(out);
    }

    // ---- MIDI file for drag and drop. split: each arrow on its own channel (FL Studio colours)
    juce::File writeMidi(bool split) {
        const auto p = snapshot();
        juce::MidiMessageSequence seq; const double q = 960;
        for (const auto& e : p.events) {
            const int ch = split ? e.lane + 1 : 1, note = eventToNote(e); const double at = e.beat * q;
            seq.addEvent(juce::MidiMessage::controllerEvent(ch, 10, juce::jlimit(0, 127, juce::roundToInt(64 + e.pan * 63))), at);
            seq.addEvent(juce::MidiMessage::pitchWheel(ch, juce::jlimit(0, 16383, juce::roundToInt(8192 + e.pitch / 12.0 * 8192))), at);
            seq.addEvent(juce::MidiMessage::noteOn(ch, note, e.vel), at);
            seq.addEvent(juce::MidiMessage::noteOff(ch, note), at + juce::jmax(30.0, e.length * q - 4));
        }
        seq.sort(); seq.updateMatchedPairs();
        juce::MidiFile file; file.setTicksPerQuarterNote(int(q)); file.addTrack(seq);
        auto target = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(split ? "StepChop split.mid" : "StepChop.mid");
        target.deleteFile();
        juce::FileOutputStream stream(target);
        if (stream.openedOk()) file.writeTo(stream);
        return target;
    }

    // ---- project state
    void getStateInformation(juce::MemoryBlock& data) override {
        juce::XmlElement x("StepChop");
        x.setAttribute("kit", kit.load()); x.setAttribute("bars", bars.load()); x.setAttribute("grid", grid.load()); x.setAttribute("sync", sync.load());
        x.setAttribute("play", playing.load()); x.setAttribute("choke", choke.load()); x.setAttribute("gate", gate.load()); x.setAttribute("midiOut", midiOut.load());
        x.setAttribute("bpm", bpm.load()); x.setAttribute("volume", volume.load()); x.setAttribute("duck", duck.load()); x.setAttribute("amount", amount.load());
        const auto p = snapshot();
        auto writeEvents = [&](const char* tag, const std::vector<Event>& list) {
            auto* parent = x.createNewChildElement(tag);
            for (const auto& e : list) {
                auto* c = parent->createNewChildElement("e");
                c->setAttribute("t", e.beat); c->setAttribute("l", e.lane); c->setAttribute("v", e.variant); c->setAttribute("vel", e.vel);
                c->setAttribute("pan", e.pan); c->setAttribute("pitch", e.pitch); c->setAttribute("slide", e.slide); c->setAttribute("len", e.length); c->setAttribute("rev", e.reverse);
            }
        };
        x.setAttribute("patternBars", p.bars); writeEvents("base", p.base); writeEvents("events", p.events);
        const juce::SpinLock::ScopedLockType sl(lock);
        for (int i = 0; i < int(kits.size()); ++i) {
            if (!kits[size_t(i)]) continue;
            auto* k = x.createNewChildElement("kit"); k->setAttribute("index", i);
            if (i >= kFactoryKits) k->setAttribute("path", paths[size_t(i - kFactoryKits)]);
            for (const auto& s : kits[size_t(i)]->slices) { auto* c = k->createNewChildElement("s"); c->setAttribute("a", s.start); c->setAttribute("b", s.end); c->setAttribute("l", s.lane); }
        }
        copyXmlToBinary(x, data);
    }
    void setStateInformation(const void* data, int size) override {
        const auto x = getXmlFromBinary(data, size);
        if (!x || !x->hasTagName("StepChop")) return;
        bars = juce::jlimit(1, 4, x->getIntAttribute("bars", 1)); grid = x->getIntAttribute("grid", 16) == 32 ? 32 : 16; sync = x->getBoolAttribute("sync", true);
        playing = x->getBoolAttribute("play"); choke = x->getBoolAttribute("choke", true); gate = x->getBoolAttribute("gate"); midiOut = x->getBoolAttribute("midiOut");
        bpm = float(x->getDoubleAttribute("bpm", 96)); volume = float(x->getDoubleAttribute("volume", 0.85)); duck = float(x->getDoubleAttribute("duck", 0.5)); amount = float(x->getDoubleAttribute("amount", 0.6));
        Pattern p; p.bars = juce::jlimit(1, 4, x->getIntAttribute("patternBars", 1));
        auto readEvents = [&](const char* tag, std::vector<Event>& list) {
            if (auto* parent = x->getChildByName(tag)) for (auto* c : parent->getChildIterator()) {
                Event e; e.beat = juce::jlimit(0.0, p.beats() - 1e-6, c->getDoubleAttribute("t")); e.lane = juce::jlimit(0, 3, c->getIntAttribute("l")); e.variant = juce::jmax(0, c->getIntAttribute("v"));
                e.vel = float(c->getDoubleAttribute("vel")); e.pan = float(c->getDoubleAttribute("pan")); e.pitch = float(c->getDoubleAttribute("pitch"));
                e.slide = float(c->getDoubleAttribute("slide")); e.length = float(c->getDoubleAttribute("len", 0.25)); e.reverse = c->getBoolAttribute("rev");
                list.push_back(e);
            }
        };
        readEvents("base", p.base); readEvents("events", p.events); replace(p);
        for (auto* k : x->getChildWithTagNameIterator("kit")) {
            const int i = k->getIntAttribute("index"); if (i < 0 || i >= int(kits.size())) continue;
            if (i >= kFactoryKits) { const juce::File f(k->getStringAttribute("path")); if (!f.existsAsFile() || loadLoop(i - kFactoryKits, f).isNotEmpty()) continue; }
            std::vector<Slice> slices;
            const juce::SpinLock::ScopedLockType sl(lock);
            for (auto* s : k->getChildIterator()) {
                const int a = juce::jlimit(0, kits[size_t(i)]->size(), s->getIntAttribute("a")), b = juce::jlimit(a, kits[size_t(i)]->size(), s->getIntAttribute("b"));
                slices.push_back({a, b, juce::jlimit(0, 3, s->getIntAttribute("l"))});
            }
            player.stop(); kits[size_t(i)]->slices = slices;
        }
        const int wanted = juce::jlimit(0, int(kits.size()) - 1, x->getIntAttribute("kit"));
        kit = kits[size_t(wanted)] ? wanted : 0;
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "StepChop 2000"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    std::atomic<double> freeBeat{0.0};
private:
    Player player;
    std::vector<Event> hits;
    std::vector<std::pair<int, int>> offs;
    juce::MidiBuffer out;
    std::array<std::atomic<int>, 32> queue{};
    std::atomic<int> queueWrite{0}, queueRead{0};
    std::atomic<bool> recRequest{false};
    double recClock = 0, liveBend = 0; float livePan = 0; int clickLeft = 0, clickStart = 0; bool clickHigh = false;
};

#include "Editor.h"
juce::AudioProcessorEditor* ChopProcessor::createEditor() { return new ChopEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChopProcessor(); }
