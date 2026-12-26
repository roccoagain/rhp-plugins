#include "PluginProcessor.h"
#include "PluginEditor.h"

TelemetryProcessor::TelemetryProcessor() : Basic("Telemetry"), Thread("Telemetry analyser") {}
// Hosts call this (and reset) whenever they like, often on every play. The reading belongs to the user, so it is only
// lost when the sample rate changes.
void TelemetryProcessor::prepareToPlay(double rate, int) {
    if (!juce::exactlyEqual(rate, preparedRate)) {
        stopThread(2000);
        preparedRate = rate;
        meter.prepare(rate);
        analyser.prepare(rate);
    }
    // Some hosts send nothing while stopped, and prepare again before the next play.
    wasPlaying = false;
    if (!isThreadRunning())
        startThread(Priority::low);
}
void TelemetryProcessor::run() {
    while (!threadShouldExit()) {
        analyser.work();
        wait(20); // often enough for the hits to move smoothly
    }
}
// True for the block where the host goes from stopped to playing within the first beat of the song (or in a count-in
// before it). Playing on from the middle is not a new start, and neither is a loop jumping back to the top.
bool TelemetryProcessor::startedFromTop() {
    const auto *head = getPlayHead();
    const auto at = head != nullptr ? head->getPosition() : juce::nullopt;
    const bool playing = at && at->getIsPlaying(), started = playing && !wasPlaying;
    wasPlaying = playing;
    const auto beat = started ? at->getPpqPosition() : juce::nullopt;
    return beat && *beat < 1;
}
void TelemetryProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    // Before anything can return, so that no start or stop is missed.
    if (startedFromTop())
        meter.restart();
    const int chans = std::min(getMainBusNumInputChannels(), b.getNumChannels());
    if (chans <= 0 || preparedRate <= 0)
        return;
    const float *left = b.getReadPointer(0), *right = chans > 1 ? b.getReadPointer(1) : nullptr;
    meter.process(left, right, b.getNumSamples());
    analyser.push(left, right, b.getNumSamples());
    // An offline render runs faster than the background thread, and nothing is waiting for it, so keep up here.
    if (isNonRealtime())
        analyser.work();
}
juce::AudioProcessorEditor *TelemetryProcessor::createEditor() { return new TelemetryEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new TelemetryProcessor(); }
