// Mastex bundle shell: parameters, .msxpreset files, A/B, undo, HQ flag, project state.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace msx {
inline juce::String u8(const char* s) { return juce::String::fromUTF8(s); }
static const char* const kAuthorLink = "";                  // put your Taplink / Linktree address here
static const char* const kExtension = ".msxpreset";

struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };   // choices: "A|B|C"
struct Factory { const char* category; const char* name; std::vector<std::pair<int, float>> set; juce::String extra {}; };
struct Spec {
    const char* name;                                       // "ChromaDust"; shown as "MSX ChromaDust"
    bool synth;
    std::vector<Info> params;
    std::vector<const char*> categories;
    std::vector<Factory> factory;
};
struct Entry { juce::File file; juce::String category, name; };

class Processor : public juce::AudioProcessor {
public:
    const Spec& spec;
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState state;
    juce::String presetName, category;
    int activeSlot = 0;

    explicit Processor(const Spec& s)
        : AudioProcessor(buses(s.synth)), spec(s), state(*this, &undo, "MSX", layout(s)) {
        for (auto& p : spec.params) raw.push_back(state.getRawParameterValue(p.id));
        juce::PropertiesFile::Options o;
        o.applicationName = spec.name; o.folderName = "Mastex"; o.filenameSuffix = "settings"; o.osxLibrarySubFolder = "Application Support";
        settings.setStorageParameters(o);
        if (!spec.factory.empty()) { presetName = u8(spec.factory[0].name); category = u8(spec.factory[0].category); }
    }
    static BusesProperties buses(bool synth) {
        auto b = BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
        return synth ? b : b.withInput("Input", juce::AudioChannelSet::stereo(), true);
    }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout(const Spec& s) {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for (auto& p : s.params) {
            const juce::ParameterID id { p.id, 1 };
            if (p.choices) l.add(std::make_unique<juce::AudioParameterChoice>(id, u8(p.name), juce::StringArray::fromTokens(u8(p.choices), "|", ""), int(p.def)));
            else l.add(std::make_unique<juce::AudioParameterFloat>(id, u8(p.name), juce::NormalisableRange<float>(p.lo, p.hi, p.step), p.def));
        }
        return l;
    }
    float value(int i) const { return raw[size_t(i)]->load(); }
    std::vector<float> current() const { std::vector<float> v; for (auto* p : raw) v.push_back(p->load()); return v; }
    std::vector<float> valuesFor(const Factory& f) const {
        std::vector<float> v; for (auto& p : spec.params) v.push_back(p.def);
        for (auto& s : f.set) v[size_t(s.first)] = s.second;
        return v;
    }
    void apply(const std::vector<float>& v) {
        for (size_t i = 0; i < spec.params.size() && i < v.size(); ++i)
            if (auto* p = state.getParameter(spec.params[i].id)) p->setValueNotifyingHost(p->convertTo0to1(v[i]));
    }

    // ---- HQ: the plugin re-prepares itself at the other rate
    bool highQuality() const { return hq; }
    void setHighQuality(bool on) {
        if (hq == on) return;
        suspendProcessing(true); hq = on;
        if (getSampleRate() > 0) prepareToPlay(getSampleRate(), getBlockSize());
        suspendProcessing(false);
    }

    // ---- presets
    juce::File root() {
        const auto saved = settings.getUserSettings()->getValue("root");
        return saved.isNotEmpty() ? juce::File(saved)
            : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Mastex/Presets").getChildFile(spec.name);
    }
    void setRoot(const juce::File& f) { settings.getUserSettings()->setValue("root", f.getFullPathName()); settings.saveIfNeeded(); }
    // Builds up to January 2027 read the Russian category names as single bytes: move those folders' presets over.
    void adoptGarbledFolders() {
        for (auto* c : spec.categories) {
            juce::String bad; for (const char* b = c; *b != 0; ++b) bad << juce::String::charToString(juce::juce_wchar(static_cast<unsigned char>(*b)));
            const auto from = root().getChildFile(bad), to = root().getChildFile(u8(c));
            if (bad == u8(c) || !from.isDirectory() || !to.createDirectory().wasOk()) continue;
            for (auto& f : from.findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension))
                if (!to.getChildFile(f.getFileName()).existsAsFile()) f.moveFileTo(to.getChildFile(f.getFileName()));
                else if (to.getChildFile(f.getFileName()).hasIdenticalContentTo(f)) f.deleteFile();
            if (from.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0) from.deleteFile();
        }
    }
    void ensureFactory() {
        adoptGarbledFolders();
        for (auto& p : spec.factory) {
            const auto f = root().getChildFile(u8(p.category)).getChildFile(juce::File::createLegalFileName(u8(p.name)) + kExtension);
            if (!f.existsAsFile()) write(f, u8(p.name), u8(p.category), valuesFor(p), p.extra);
        }
    }
    std::vector<Entry> scan() {
        std::vector<Entry> list;
        for (auto* c : spec.categories) {
            auto files = root().getChildFile(u8(c)).findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
            files.sort();
            for (auto& f : files) list.push_back({f, u8(c), f.getFileNameWithoutExtension()});
        }
        return list;
    }
    bool write(const juce::File& f, const juce::String& name, const juce::String& cat, const std::vector<float>& v, const juce::String& more = {}) {
        juce::XmlElement xml("MSXPreset");
        if (more.isNotEmpty()) xml.setAttribute("extra", more);
        xml.setAttribute("plugin", spec.name); xml.setAttribute("name", name); xml.setAttribute("category", cat);
        for (size_t i = 0; i < spec.params.size(); ++i) { auto* p = xml.createNewChildElement("P"); p->setAttribute("id", spec.params[i].id); p->setAttribute("value", double(v[i])); }
        return f.getParentDirectory().createDirectory().wasOk() && xml.writeTo(f);
    }
    bool load(const Entry& entry) {
        const auto xml = juce::XmlDocument::parse(entry.file);
        if (!xml || !xml->hasTagName("MSXPreset") || xml->getStringAttribute("plugin") != spec.name) return false;
        std::vector<float> v; for (auto& p : spec.params) v.push_back(p.def);
        for (auto* e : xml->getChildWithTagNameIterator("P"))
            for (size_t i = 0; i < spec.params.size(); ++i)
                if (e->getStringAttribute("id") == spec.params[i].id) {
                    const float x = float(e->getDoubleAttribute("value"));
                    if (std::isfinite(x)) v[i] = juce::jlimit(spec.params[i].lo, spec.params[i].hi, x);
                }
        undo.beginNewTransaction();
        apply(v); applyExtra(xml->getStringAttribute("extra")); presetName = entry.name; category = entry.category;
        return true;
    }
    bool save(const juce::String& name, const juce::String& cat) {
        const auto clean = juce::File::createLegalFileName(name.trim());
        if (clean.isEmpty() || !write(root().getChildFile(cat).getChildFile(clean + kExtension), clean, cat, current(), extra())) return false;
        presetName = clean; category = cat; return true;
    }
    void stepPreset(int delta) {
        const auto list = scan(); if (list.empty()) return;
        const int n = int(list.size()); int at = delta > 0 ? -1 : 0;
        for (int i = 0; i < n; ++i) if (list[size_t(i)].name == presetName && list[size_t(i)].category == category) at = i;
        load(list[size_t(((at + delta) % n + n) % n)]);
    }
    juce::StringArray favourites() { return juce::StringArray::fromLines(settings.getUserSettings()->getValue("favourites")); }
    void toggleFavourite(const Entry& e) {
        auto f = favourites(); const auto key = e.category + "/" + e.name;
        if (f.contains(key)) f.removeString(key); else f.add(key);
        settings.getUserSettings()->setValue("favourites", f.joinIntoString("\n")); settings.saveIfNeeded();
    }
    void compare(int slot) {
        if (slot == activeSlot) return;
        slots[size_t(activeSlot)] = current(); more[size_t(activeSlot)] = extra();
        if (slots[size_t(slot)].empty()) { slots[size_t(slot)] = current(); more[size_t(slot)] = extra(); }
        activeSlot = slot; apply(slots[size_t(slot)]); applyExtra(more[size_t(slot)]);
    }
    virtual void audition(const Entry&) {}
    // data a preset holds besides parameters (drawn patterns and the like)
    virtual juce::String extra() const { return {}; }
    virtual void applyExtra(const juce::String&) {}

    void getStateInformation(juce::MemoryBlock& dest) override {
        auto tree = state.copyState();
        tree.setProperty("presetName", presetName, nullptr); tree.setProperty("category", category, nullptr); tree.setProperty("hq", hq, nullptr);
        if (auto xml = tree.createXml()) copyXmlToBinary(*xml, dest);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) if (xml->hasTagName("MSX")) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            state.replaceState(tree);
            presetName = tree.getProperty("presetName", presetName).toString(); category = tree.getProperty("category", category).toString();
            setHighQuality(bool(tree.getProperty("hq", true)));
        }
    }
    const juce::String getName() const override { return juce::String("MSX ") + spec.name; }
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    void releaseResources() override {}

private:
    std::vector<std::atomic<float>*> raw;
    juce::ApplicationProperties settings;
    std::array<std::vector<float>, 2> slots;
    std::array<juce::String, 2> more;
    bool hq = true;
};
}
