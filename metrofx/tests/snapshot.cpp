// Renders the window to a PNG and pushes audio through the plugin (CI check).
#include "../src/Plugin.cpp"
int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    MetroProcessor proc;
    proc.prepareToPlay(44100, 512);
    proc.loadRoute(6);
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0; juce::Random r(1);
    for (int i = 0; i < 300; ++i) { for (int c = 0; c < 2; ++c) for (int n = 0; n < 512; ++n) audio.setSample(c, n, r.nextFloat() * 0.6f - 0.3f);
        proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); }
    juce::MemoryBlock state; proc.getStateInformation(state);
    MetroProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (peak < 0.05f || peak > 0.97f || other.transfers.load() != proc.transfers.load()) return 2;
    proc.randomTrip(); proc.loadRoute(3);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "ui.png");
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream) ? 0 : 1;
}
