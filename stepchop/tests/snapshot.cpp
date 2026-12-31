// Renders the window to a PNG and pushes some audio through the plugin (CI check).
#include "../src/Plugin.cpp"
int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    ChopProcessor proc;
    proc.prepareToPlay(44100, 512);
    proc.sync = false; proc.playing = true; proc.midiOut = true; proc.bars = 2; proc.doAutoBeat(); proc.doMagic();
    juce::AudioBuffer<float> audio(2, 512); juce::MidiBuffer midi; float peak = 0; int notes = 0;
    for (int i = 0; i < 400; ++i) { proc.processBlock(audio, midi); peak = juce::jmax(peak, audio.getMagnitude(0, 512)); for (const auto m : midi) notes += m.getMessage().isNoteOn(); midi.clear(); }
    juce::MemoryBlock state; proc.getStateInformation(state);
    ChopProcessor other; other.setStateInformation(state.getData(), int(state.getSize()));
    if (peak < 0.1f || notes == 0 || other.snapshot().events.size() != proc.snapshot().events.size() || proc.writeMidi(true).getSize() < 50) return 2;
    for (int i = 0; i < 4; ++i) proc.hit(i);
    proc.processBlock(audio, midi);
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "ui.png");
    out.deleteFile();
    juce::FileOutputStream stream(out);
    return juce::PNGImageFormat().writeImageToStream(image, stream) ? 0 : 1;
}
