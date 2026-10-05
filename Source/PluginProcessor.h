#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include "SumEngine.h"

class AutoSumProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    AutoSumProcessor();
    ~AutoSumProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;

    // Message thread
    void loadSong (const juce::File& file);
    juce::String getSongName() const;
    juce::String getStatus() const;
    std::shared_ptr<const autosum::Rendered> getNoteForUI() const;
    std::shared_ptr<const autosum::Peaks>    getSourcePeaksForUI() const;
    double getSongSeconds() const { return songSeconds.load(); }
    int getSongChannels() const { return songChannels.load(); }

    // Audio thread (called by voices)
    std::shared_ptr<const autosum::Rendered> getNoteForAudio() const { return audioNote; }

    std::atomic<float>* attackParam  = nullptr;
    std::atomic<float>* decayParam   = nullptr;
    std::atomic<float>* sustainParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* loopParam    = nullptr;
    std::atomic<float>* pulseParam   = nullptr;   // applied live by the voices, no re-render
    std::atomic<float>* tlPulseParam = nullptr;   // Time-lapse's own Pulse

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void timerCallback() override;   // frees rendered notes nobody is using
    void renderLoop();               // runs on the render thread
    bool readSong (const juce::File& file);
    autosum::Settings readSettings() const;
    bool hasPendingFile() const;
    void publish (autosum::Rendered&& r);
    void setStatus (const juce::String& s);

    struct RenderThread : juce::Thread
    {
        explicit RenderThread (AutoSumProcessor& p) : juce::Thread ("AutoSum render"), owner (p) {}
        void run() override { owner.renderLoop(); }
        AutoSumProcessor& owner;
    };

    juce::Synthesiser synth;
    autosum::Engine engine;               // render thread only
    juce::AudioFormatManager formatManager;
    RenderThread renderThread { *this };

    // Rendered note handoff. The audio thread only ever try-locks.
    mutable juce::SpinLock noteLock;
    std::shared_ptr<const autosum::Rendered> currentNote;
    std::shared_ptr<const autosum::Rendered> audioNote;     // audio thread's copy

    // Keeps every published note alive until no voice uses it,
    // so memory is never freed on the audio thread.
    std::mutex poolMutex;
    std::vector<std::shared_ptr<const autosum::Rendered>> releasePool;

    mutable std::mutex uiMutex;
    juce::String songName, songPath, status { "Drop a song here or click Open song..." };
    std::shared_ptr<const autosum::Peaks> sourcePeaks;
    std::atomic<double> songSeconds { 0.0 };
    std::atomic<int> songChannels { 0 };

    float lastGain = -1.0f;              // audio thread: smooths Output changes between blocks

    mutable std::mutex fileMutex;
    juce::File pendingFile;

    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* lockParam = nullptr;
    std::atomic<float>* lockToParam = nullptr;
    std::atomic<float>* focusParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* motionParam = nullptr;
    std::atomic<float>* motionTimeParam = nullptr;
    std::atomic<float>* densityParam = nullptr;
    std::atomic<float>* scatterParam = nullptr;
    std::atomic<float>* tlDirectionParam = nullptr;
    std::atomic<float>* tlWidthParam = nullptr;
    std::atomic<float>* buildOnParam = nullptr;
    std::atomic<float>* scanDirectionParam = nullptr;
    std::atomic<float>* glideParam = nullptr;
    std::atomic<float>* scanWidthParam = nullptr;
    std::atomic<float>* lengthParam = nullptr;
    std::atomic<float>* grainParam = nullptr;
    std::atomic<float>* brightParam = nullptr;
    std::atomic<float>* scanParam = nullptr;
    std::atomic<float>* followParam = nullptr;
    std::atomic<float>* gainParam = nullptr;
    std::atomic<float>* useSectionParam = nullptr;
    std::atomic<float>* selStartParam = nullptr;
    std::atomic<float>* selEndParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoSumProcessor)
};
