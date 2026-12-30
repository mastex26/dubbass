// Renders the plugin window to a PNG (used by CI to check the look).
#include "../src/Plugin.cpp"
int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    DesmoProcessor proc;
    proc.prepareToPlay(44100, 512);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0);
    for (int i = 0; i < 60; ++i) { proc.processBlock(audio, midi); midi.clear(); }
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "ui.png");
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream) ? 0 : 1;
}
