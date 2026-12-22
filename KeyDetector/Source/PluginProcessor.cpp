#include "PluginProcessor.h"
#include "PluginEditor.h"

KeyDetectorProcessor::KeyDetectorProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      Thread("Key Detector analyser") {}
bool KeyDetectorProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet();
    return out == b.getMainInputChannelSet() &&
           (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}
// Hosts call this whenever they like, often on every play, so the reading is only lost when the sample rate changes.
void KeyDetectorProcessor::prepareToPlay(double rate, int) {
    if (!juce::exactlyEqual(rate, preparedRate)) {
        stopThread(2000);
        preparedRate = rate;
        analyser.prepare(rate);
    }
    if (!isThreadRunning())
        startThread(Priority::low);
}
void KeyDetectorProcessor::run() {
    while (!threadShouldExit()) {
        analyser.work();
        wait(50);
    }
}
void KeyDetectorProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &) {
    const int chans = std::min(getMainBusNumInputChannels(), b.getNumChannels());
    if (chans <= 0 || preparedRate <= 0)
        return;
    analyser.push(b.getReadPointer(0), chans > 1 ? b.getReadPointer(1) : nullptr, b.getNumSamples());
    // An offline render runs faster than the background thread, and nothing is waiting for it, so keep up here.
    if (isNonRealtime())
        analyser.work();
}
juce::AudioProcessorEditor *KeyDetectorProcessor::createEditor() { return new KeyDetectorEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new KeyDetectorProcessor(); }
