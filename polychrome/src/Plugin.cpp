// MSX PolyChrome 2000 - plugin shell: parameters, MIDI, presets.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Presets.h"

inline juce::String u8s(const char* s) { return juce::String::fromUTF8(s); }
static const char* const kAuthorLink = "";                 // put your Taplink / Linktree address here
static const char* const kExtension = ".msxpreset";

struct PresetEntry { juce::File file; juce::String category, name; };

class PolyProcessor : public juce::AudioProcessor {
public:
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState state;
    juce::String presetName { u8s("Жидкий хром") }, category { "Leads" };
    std::atomic<float> shownX { 0.35f }, shownY { 0.35f };
    std::atomic<int> voices { 0 }, auditionRequest { -1 };
    std::array<std::atomic<float>, 2048> scope {};
    std::atomic<int> scopePos { 0 };

    PolyProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                      state(*this, &undo, "PolyChrome", layout()) {
        for (int i = 0; i < pc::kNumParams; ++i) raw[size_t(i)] = state.getRawParameterValue(pc::params()[size_t(i)].id);
        juce::PropertiesFile::Options o;
        o.applicationName = "PolyChrome 2000"; o.folderName = "Mastex"; o.filenameSuffix = "settings"; o.osxLibrarySubFolder = "Application Support";
        settings.setStorageParameters(o);
    }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for (auto& p : pc::params()) {
            const juce::ParameterID id { p.id, 1 };
            if (p.choices) l.add(std::make_unique<juce::AudioParameterChoice>(id, u8s(p.name), juce::StringArray::fromTokens(u8s(p.choices), "|", ""), int(p.def)));
            else l.add(std::make_unique<juce::AudioParameterFloat>(id, u8s(p.name), juce::NormalisableRange<float>(p.lo, p.hi, p.step), p.def));
        }
        return l;
    }

    // ---- audio ----
    void prepareToPlay(double rate, int) override { sampleRate = rate; synth.engine.set(current()); synth.prepare(rate, hq); setLatencySamples(synth.latency()); auditionLeft = 0; }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void setHighQuality(bool on) {
        if (hq == on) return;
        suspendProcessing(true); hq = on;
        if (sampleRate > 0) { synth.prepare(sampleRate, hq); setLatencySamples(synth.latency()); }
        suspendProcessing(false);
    }
    bool highQuality() const { return hq; }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        auto& e = synth.engine;
        e.set(current());
        double bpm = 120, ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) ppq = *q;
        }
        const int request = auditionRequest.exchange(-1);
        if (request >= 0) { endAudition(); auditionRoot = request; for (int n : kChord) e.noteOn(auditionRoot + n, 0.8f); auditionLeft = int(sampleRate * 1.3); }
        float* l = buffer.getWritePointer(0); float* r = buffer.getWritePointer(1);
        int done = 0;
        auto renderTo = [&](int to) {
            if (to <= done) return;
            synth.process(l + done, r + done, to - done, bpm, ppq < 0 ? -1.0 : ppq + done * bpm / (60 * sampleRate));
            done = to;
        };
        for (const auto meta : midi) {
            renderTo(juce::jlimit(0, total, meta.samplePosition));
            const auto m = meta.getMessage();
            if (m.isNoteOn()) e.noteOn(m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff()) e.noteOff(m.getNoteNumber());
            else if (m.isController() && m.getControllerNumber() == 1) e.setWheel(m.getControllerValue() / 127.0f);
            else if (m.isSustainPedalOn()) e.setSustain(true);
            else if (m.isSustainPedalOff()) e.setSustain(false);
            else if (m.isPitchWheel()) e.setBend((m.getPitchWheelValue() - 8192) / 4096.0f);
            else if (m.isAllNotesOff() || m.isAllSoundOff()) e.allOff();
        }
        renderTo(total);
        if (auditionLeft > 0 && (auditionLeft -= total) <= 0) endAudition();
        shownX = e.morphX(); shownY = e.morphY(); voices = e.activeVoices();
        int p = scopePos.load(std::memory_order_relaxed);
        for (int i = 0; i < total; ++i) { scope[size_t(p)].store(0.5f * (l[i] + r[i]), std::memory_order_relaxed); p = (p + 1) & 2047; }
        scopePos = p;
    }

    // ---- presets ----
    juce::File root() {
        const auto saved = settings.getUserSettings()->getValue("root");
        return saved.isNotEmpty() ? juce::File(saved)
            : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Mastex/Presets/PolyChrome 2000");
    }
    void setRoot(const juce::File& f) { settings.getUserSettings()->setValue("root", f.getFullPathName()); settings.saveIfNeeded(); }
    void ensureFactory() {
        for (auto& p : pc::factory()) {
            const auto f = root().getChildFile(p.category).getChildFile(u8s(p.name) + kExtension);
            if (!f.existsAsFile()) write(f, u8s(p.name), p.category, pc::valuesFor(p));
        }
    }
    std::vector<PresetEntry> scan() {
        std::vector<PresetEntry> list;
        for (auto* c : pc::categories()) {
            auto files = root().getChildFile(c).findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
            files.sort();
            for (auto& f : files) list.push_back({f, c, f.getFileNameWithoutExtension()});
        }
        return list;
    }
    bool write(const juce::File& f, const juce::String& name, const juce::String& cat, const pc::Values& v) {
        juce::XmlElement xml("MSXPreset");
        xml.setAttribute("plugin", "PolyChrome 2000"); xml.setAttribute("name", name); xml.setAttribute("category", cat);
        for (int i = 0; i < pc::kNumParams; ++i) { auto* p = xml.createNewChildElement("P"); p->setAttribute("id", pc::params()[size_t(i)].id); p->setAttribute("value", double(v[size_t(i)])); }
        return f.getParentDirectory().createDirectory().wasOk() && xml.writeTo(f);
    }
    bool load(const PresetEntry& entry) {
        const auto xml = juce::XmlDocument::parse(entry.file);
        if (!xml || !xml->hasTagName("MSXPreset") || xml->getStringAttribute("plugin") != "PolyChrome 2000") return false;
        pc::Values v = pc::defaults();
        for (auto* p : xml->getChildWithTagNameIterator("P"))
            for (int i = 0; i < pc::kNumParams; ++i)
                if (p->getStringAttribute("id") == pc::params()[size_t(i)].id) {
                    const float x = float(p->getDoubleAttribute("value"));
                    if (std::isfinite(x)) v[size_t(i)] = juce::jlimit(pc::params()[size_t(i)].lo, pc::params()[size_t(i)].hi, x);
                }
        undo.beginNewTransaction();
        apply(v);
        presetName = entry.name; category = entry.category;
        return true;
    }
    bool save(const juce::String& name, const juce::String& cat) {
        const auto clean = juce::File::createLegalFileName(name.trim());
        if (clean.isEmpty() || !write(root().getChildFile(cat).getChildFile(clean + kExtension), clean, cat, current())) return false;
        presetName = clean; category = cat; return true;
    }
    void stepPreset(int delta) {
        const auto list = scan();
        if (list.empty()) return;
        int at = delta > 0 ? -1 : 0;
        for (int i = 0; i < int(list.size()); ++i) if (list[size_t(i)].name == presetName && list[size_t(i)].category == category) at = i;
        const int n = int(list.size());
        load(list[size_t(((at + delta) % n + n) % n)]);
    }
    bool isFavourite(const PresetEntry& e) { return favourites().contains(e.category + "/" + e.name); }
    void toggleFavourite(const PresetEntry& e) {
        auto f = favourites(); const auto key = e.category + "/" + e.name;
        if (f.contains(key)) f.removeString(key); else f.add(key);
        settings.getUserSettings()->setValue("favourites", f.joinIntoString("\n")); settings.saveIfNeeded();
    }

    pc::Values current() const { pc::Values v; for (int i = 0; i < pc::kNumParams; ++i) v[size_t(i)] = raw[size_t(i)]->load(); return v; }
    void apply(const pc::Values& v) {
        for (int i = 0; i < pc::kNumParams; ++i)
            if (auto* p = state.getParameter(pc::params()[size_t(i)].id)) p->setValueNotifyingHost(p->convertTo0to1(v[size_t(i)]));
    }
    void compare(int slot) {                                  // A/B
        if (slot == activeSlot) return;
        slots[size_t(activeSlot)] = current(); if (!slotUsed[size_t(slot)]) slots[size_t(slot)] = current();
        slotUsed[0] = slotUsed[1] = true; activeSlot = slot; apply(slots[size_t(slot)]);
    }
    int activeSlot = 0;

    void getStateInformation(juce::MemoryBlock& dest) override {
        auto tree = state.copyState();
        tree.setProperty("presetName", presetName, nullptr); tree.setProperty("category", category, nullptr); tree.setProperty("hq", hq, nullptr);
        if (auto xml = tree.createXml()) copyXmlToBinary(*xml, dest);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) if (xml->hasTagName("PolyChrome")) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            state.replaceState(tree);
            presetName = tree.getProperty("presetName", presetName).toString(); category = tree.getProperty("category", category).toString();
            setHighQuality(bool(tree.getProperty("hq", false)));
        }
    }

    const juce::String getName() const override { return "MSX PolyChrome 2000"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

private:
    juce::StringArray favourites() { return juce::StringArray::fromLines(settings.getUserSettings()->getValue("favourites")); }
    void endAudition() { if (auditionRoot >= 0) for (int n : kChord) synth.engine.noteOff(auditionRoot + n); auditionRoot = -1; auditionLeft = 0; }
    static constexpr int kChord[4] = {0, 3, 7, 10};
    std::array<std::atomic<float>*, pc::kNumParams> raw {};
    pc::Synth synth;
    juce::ApplicationProperties settings;
    std::array<pc::Values, 2> slots {}; bool slotUsed[2] {};
    double sampleRate = 0;
    int auditionRoot = -1, auditionLeft = 0;
    bool hq = true;
};

#include "Editor.h"
juce::AudioProcessorEditor* PolyProcessor::createEditor() { return new PolyEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PolyProcessor(); }
