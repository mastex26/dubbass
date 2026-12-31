#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

using namespace metro;
using Apvts = juce::AudioProcessorValueTreeState;
static juce::String U(const char* s) { return juce::String::fromUTF8(s); }
static juce::String valueId(int k, int p) { return juce::String(stations()[size_t(k)].id) + "_" + juce::String(p); }
static juce::String onId(int k) { return juce::String(stations()[size_t(k)].id) + "_on"; }
static juce::String inId(int a) { return "in" + juce::String(a); }

static Apvts::ParameterLayout layout() {
    Apvts::ParameterLayout l; const Settings d;
    auto knob = [&](const juce::String& id, const juce::String& name, float def) { l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name, 0.0f, 1.0f, def)); };
    auto flag = [&](const juce::String& id, const juce::String& name, bool def) { l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def)); };
    knob("dryWet", "Dry/Wet", 1.0f); knob("feedback", "Loop feedback", 0.5f);
    for (int k = 0; k < kStations; ++k) {
        const auto& s = stations()[size_t(k)];
        flag(onId(k), U(s.name) + " on", k == 27 || k == 29);
        for (int p = 0; p < 3; ++p) knob(valueId(k, p), U(s.name) + " " + s.params[p], s.def[p]);
    }
    for (int a = 0; a < kLines; ++a) flag(inId(a), "Input " + juce::String(a + 1), a == Red);
    return l;
}

class MetroProcessor : public juce::AudioProcessor {
public:
    MetroProcessor() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                       engine(std::make_unique<Engine>()) { loadRoute(0); }
    Apvts state{*this, nullptr, "MetroFX", layout()};
    std::atomic<uint64_t> transfers{0};
    std::atomic<uint32_t> solo{0};
    std::atomic<bool> night{true};
    std::array<std::atomic<bool>, kStations> alarm{};

    Settings settings() const {
        Settings s;
        for (int k = 0; k < kStations; ++k) { s.on[size_t(k)] = raw.on[size_t(k)]->load() > 0.5f; for (int p = 0; p < 3; ++p) s.value[size_t(k)][size_t(p)] = raw.value[size_t(k)][size_t(p)]->load(); }
        s.inputs = 0; for (int a = 0; a < kLines; ++a) if (raw.in[size_t(a)]->load() > 0.5f) s.inputs |= 1u << a;
        s.transfers = transfers; s.solo = solo; s.dryWet = raw.dryWet->load(); s.feedback = raw.feedback->load();
        return s;
    }
    void set(const juce::String& id, float v) { if (auto* p = state.getParameter(id)) p->setValueNotifyingHost(v); }
    void apply(const Settings& s) {
        for (int k = 0; k < kStations; ++k) { set(onId(k), s.on[size_t(k)] ? 1.0f : 0.0f); for (int p = 0; p < 3; ++p) set(valueId(k, p), s.value[size_t(k)][size_t(p)]); }
        for (int a = 0; a < kLines; ++a) set(inId(a), (s.inputs >> a) & 1 ? 1.0f : 0.0f);
        set("dryWet", s.dryWet); set("feedback", s.feedback); transfers = s.transfers; solo = s.solo;
    }
    void loadRoute(int i) { apply(settingsFor(routes()[size_t(i)])); }
    void randomTrip() {
        auto& r = juce::Random::getSystemRandom();
        Settings s; s.inputs = 0; s.on[27] = s.on[29] = true; s.dryWet = state.getRawParameterValue("dryWet")->load();
        std::array<int, 7> lines{{Red, Green, Yellow, Orange, Violet, Cyan, Brown}};
        for (int i = 6; i > 0; --i) std::swap(lines[size_t(i)], lines[size_t(r.nextInt(i + 1))]);
        std::vector<int> path(lines.begin(), lines.begin() + 2 + r.nextInt(2));
        std::sort(path.begin(), path.end()); if (r.nextBool()) path.push_back(Blue);
        s.inputs = 1u << path.front();
        for (size_t i = 0; i + 1 < path.size(); ++i) s.link(path[i], path[i + 1], true);
        for (int line : path) {
            std::vector<int> here; for (int k = 0; k < kStations; ++k) if (stations()[size_t(k)].line == line) here.push_back(k);
            const int count = line == Brown ? 3 : 1 + (r.nextInt(4) == 0);
            for (int c = 0; c < count; ++c) { const int k = here[size_t(r.nextInt(int(here.size())))]; s.on[size_t(k)] = true;
                for (int p = 0; p < 3; ++p) s.value[size_t(k)][size_t(p)] = juce::jlimit(0.0f, 1.0f, stations()[size_t(k)].def[p] + (r.nextFloat() - 0.5f) * 0.4f); }
        }
        if (r.nextInt(3) == 0 && path.size() > 1) s.link(path.back(), path.front(), true);
        s.feedback = 0.25f + 0.35f * r.nextFloat();
        apply(s);
    }

    std::unique_ptr<juce::XmlElement> toXml() {
        auto tree = state.copyState();
        tree.setProperty("transfers", juce::String(juce::int64(transfers.load())), nullptr);
        tree.setProperty("solo", int(solo.load()), nullptr); tree.setProperty("night", night.load(), nullptr);
        return tree.createXml();
    }
    bool fromXml(const juce::XmlElement& x) {
        if (!x.hasTagName("MetroFX")) return false;
        const auto tree = juce::ValueTree::fromXml(x); state.replaceState(tree);
        transfers = uint64_t(tree.getProperty("transfers").toString().getLargeIntValue());
        solo = uint32_t(int(tree.getProperty("solo"))); night = bool(tree.getProperty("night", true));
        return true;
    }

    void prepareToPlay(double sampleRate, int) override { engine->prepare(sampleRate); setLatencySamples(engine->latency()); }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && b.getMainInputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        double bpm = 120, ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) if (pos->getIsPlaying()) ppq = *q;
        }
        engine->process(audio.getWritePointer(0), audio.getWritePointer(1), audio.getNumSamples(), settings(), bpm, ppq);
        for (int k = 0; k < kStations; ++k) alarm[size_t(k)] = engine->alarm[size_t(k)];
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MetroFX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override { if (auto x = toXml()) copyXmlToBinary(*x, data); }
    void setStateInformation(const void* data, int size) override { if (auto x = getXmlFromBinary(data, size)) fromXml(*x); }

private:
    struct Raw { std::array<std::atomic<float>*, kStations> on{}; std::array<std::array<std::atomic<float>*, 3>, kStations> value{}; std::array<std::atomic<float>*, kLines> in{}; std::atomic<float>* dryWet{}; std::atomic<float>* feedback{}; };
    Raw raw = [this] {                                     // looked up once, so the audio thread builds no strings
        Raw r;
        for (int k = 0; k < kStations; ++k) { r.on[size_t(k)] = state.getRawParameterValue(onId(k)); for (int p = 0; p < 3; ++p) r.value[size_t(k)][size_t(p)] = state.getRawParameterValue(valueId(k, p)); }
        for (int a = 0; a < kLines; ++a) r.in[size_t(a)] = state.getRawParameterValue(inId(a));
        r.dryWet = state.getRawParameterValue("dryWet"); r.feedback = state.getRawParameterValue("feedback");
        return r;
    }();
    std::unique_ptr<Engine> engine;
};

#include "Editor.h"
juce::AudioProcessorEditor* MetroProcessor::createEditor() { return new MetroEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MetroProcessor(); }
