#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

namespace {
using Apvts = juce::AudioProcessorValueTreeState;

Apvts::ParameterLayout layout() {
    Apvts::ParameterLayout l;
    auto knob = [&](const char* id, const char* name, float def) {
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name, 0.0f, 1.0f, def));
    };
    knob("grit", "Grit", 0.5f); knob("speed", "Speed", 0.3f);
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"variety", 1}, "Variety", 1, dubbass::kNumSounds, dubbass::kNumSounds));
    knob("sub", "Sub", 0.7f); knob("volume", "Volume", 0.8f);
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"seed", 1}, "Shuffle", 1, 9999, 1));
    return l;
}
}

class DubBassProcessor : public juce::AudioProcessor {
public:
    DubBassProcessor() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    Apvts state{*this, nullptr, "DubBass", layout()};
    juce::MidiKeyboardState keyboard;

    void prepareToPlay(double sampleRate, int) override { engine.prepare(sampleRate); }
    void releaseResources() override { engine.allNotesOff(); }
    void reset() override { engine.allNotesOff(); }
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = audio.getNumSamples();
        audio.clear();
        keyboard.processNextMidiBuffer(midi, 0, total, true);

        auto value = [&](const char* id) { return state.getRawParameterValue(id)->load(); };
        engine.setParams({value("grit"), value("speed"), value("sub"), value("volume"), int(value("variety")), int(value("seed"))});

        double bpm = 140.0, ppq = -1.0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition()) {
                if (auto b = pos->getBpm()) bpm = *b;
                if (auto q = pos->getPpqPosition()) if (pos->getIsPlaying()) ppq = *q;
            }

        auto* left = audio.getWritePointer(0);
        auto* right = audio.getWritePointer(1);
        int done = 0;
        auto renderTo = [&](int end) {
            if (end <= done) return;
            engine.process(left + done, right + done, end - done, bpm, ppq < 0 ? -1.0 : ppq + done * bpm / 60.0 / getSampleRate());
            done = end;
        };
        for (const auto event : midi) {
            renderTo(juce::jlimit(0, total, event.samplePosition));
            const auto m = event.getMessage();
            if (m.isNoteOn()) engine.noteOn(m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff()) engine.noteOff(m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
        }
        renderTo(total);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DubBass"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) state.replaceState(juce::ValueTree::fromXml(*xml));
    }
private:
    dubbass::Engine engine;
};

class DubBassEditor : public juce::AudioProcessorEditor {
public:
    explicit DubBassEditor(DubBassProcessor& p)
        : AudioProcessorEditor(p), processor(p), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard) {
        const char* ids[] = {"grit", "speed", "variety", "sub", "volume"};
        const char* names[] = {"GRIT", "SPEED", "VARIETY", "SUB", "VOLUME"};
        for (int i = 0; i < 5; ++i) {
            auto& s = sliders[i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xff9dff3a));
            labels[i].setText(names[i], juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(s); addAndMakeVisible(labels[i]);
            attachments[i] = std::make_unique<Apvts::SliderAttachment>(p.state, ids[i], s);
        }
        shuffle.onClick = [this] {
            auto* seed = processor.state.getParameter("seed");
            seed->beginChangeGesture();
            seed->setValueNotifyingHost(juce::Random::getSystemRandom().nextFloat());
            seed->endChangeGesture();
        };
        help.setText("Force a sound (FL keys): C1 wobble, C#1 growl, D1 reese, D#1 screech, E1 metal", juce::dontSendNotification);
        help.setJustificationType(juce::Justification::centred);
        keys.setLowestVisibleKey(12);
        keys.setOctaveForMiddleC(5);
        addAndMakeVisible(shuffle); addAndMakeVisible(help); addAndMakeVisible(keys);
        setSize(560, 290);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15171c));
        g.setColour(juce::Colour(0xff9dff3a));
        g.setFont(juce::FontOptions(26.0f, juce::Font::bold));
        g.drawText("DUBBASS", 20, 10, 200, 34, juce::Justification::centredLeft);
    }
    void resized() override {
        shuffle.setBounds(getWidth() - 130, 12, 110, 30);
        for (int i = 0; i < 5; ++i) {
            sliders[i].setBounds(20 + i * 104, 56, 104, 90);
            labels[i].setBounds(20 + i * 104, 146, 104, 20);
        }
        help.setBounds(10, 176, getWidth() - 20, 24);
        keys.setBounds(10, 206, getWidth() - 20, 74);
    }
private:
    DubBassProcessor& processor;
    juce::Slider sliders[5];
    juce::Label labels[5], help;
    std::unique_ptr<Apvts::SliderAttachment> attachments[5];
    juce::TextButton shuffle{"SHUFFLE"};
    juce::MidiKeyboardComponent keys;
};

juce::AudioProcessorEditor* DubBassProcessor::createEditor() { return new DubBassEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DubBassProcessor(); }
