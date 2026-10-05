#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr double kMaxSongSeconds = 20.0 * 60.0;

struct SumSound : juce::SynthesiserSound
{
    bool appliesToNote (int) override    { return true; }
    bool appliesToChannel (int) override { return true; }
};

class SumVoice : public juce::SynthesiserVoice
{
public:
    explicit SumVoice (AutoSumProcessor& p) : proc (p) {}

    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<SumSound*> (s) != nullptr; }

    void startNote (int midiNote, float velocity, juce::SynthesiserSound*, int pitchWheel) override
    {
        note = proc.getNoteForAudio();
        if (note == nullptr || note->left.size() < 2) { finish(); return; }

        pos   = 0.0;
        level = velocity;
        loop  = proc.loopParam->load() > 0.5f;
        baseIncrement = (juce::MidiMessage::getMidiNoteInHertz (midiNote) / note->rootHz)
                      * (note->sampleRate / getSampleRate());
        bend = wheelToRatio (pitchWheel);
        groovePos = 0.0;                                   // the groove starts on its strongest hit
        grooveInc = 1.0 / (juce::jmax (0.1, note->barSeconds) * getSampleRate());

        env.setSampleRate (getSampleRate());
        env.setParameters ({ proc.attackParam->load() / 1000.0f,
                             proc.decayParam->load() / 1000.0f,
                             proc.sustainParam->load() / 100.0f,
                             proc.releaseParam->load() / 1000.0f });
        env.reset();
        env.noteOn();
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff) env.noteOff();
        else              finish();
    }

    void pitchWheelMoved (int value) override { bend = wheelToRatio (value); }
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (note == nullptr) return;
        const auto& L = note->left;
        const auto& R = note->right;
        const int len = (int) L.size();
        const double inc = baseIncrement * bend;
        const bool stereo = out.getNumChannels() > 1;

        // Pulse: the song's groove as a volume pattern, at the song's tempo whatever key is played.
        const auto& groove = note->groove;
        const auto* pulseSrc = note->mode == autosum::Mode::TimeLapse ? proc.tlPulseParam : proc.pulseParam;
        const float pulse = note->pulseAllowed ? pulseSrc->load() / 100.0f : 0.0f;
        const bool useGroove = pulse > 0.0f && groove.size() == (size_t) autosum::kGrooveSteps;

        // Notes that don't loop fade out over their last 5 ms instead of stopping with a click.
        const double fadeLen = 0.005 * getSampleRate();

        for (int i = 0; i < num; ++i)
        {
            if (pos >= len - 1)
            {
                if (! loop) { finish(); return; }
                pos = std::fmod (pos, (double) len);
            }
            const int i0 = (int) pos;
            const int i1 = (i0 + 1 < len) ? i0 + 1 : 0;
            const float fr = (float) (pos - i0);
            float e = env.getNextSample() * level;
            const float l  = L[(size_t) i0] + (L[(size_t) i1] - L[(size_t) i0]) * fr;
            const float r  = R[(size_t) i0] + (R[(size_t) i1] - R[(size_t) i0]) * fr;

            if (! loop)
            {
                const double remaining = ((double) len - 1.0 - pos) / inc;
                if (remaining < fadeLen) e *= (float) (remaining / fadeLen);
            }
            if (useGroove)
            {
                const double gp = groovePos * autosum::kGrooveSteps;
                const int g0 = (int) gp % autosum::kGrooveSteps, g1 = (g0 + 1) % autosum::kGrooveSteps;
                const float gf = (float) (gp - std::floor (gp));
                const float gv = groove[(size_t) g0] + (groove[(size_t) g1] - groove[(size_t) g0]) * gf;
                e *= (1.0f - pulse) + pulse * gv;
            }
            groovePos += grooveInc;
            if (groovePos >= 1.0) groovePos -= 1.0;

            if (stereo)
            {
                out.addSample (0, start + i, l * e);
                out.addSample (1, start + i, r * e);
            }
            else
            {
                out.addSample (0, start + i, 0.5f * (l + r) * e);
            }

            pos += inc;
            if (! env.isActive()) { finish(); return; }
        }
    }

private:
    static double wheelToRatio (int wheel)
    {
        const double semis = ((wheel - 8192) / 8192.0) * 2.0; // +/- 2 semitones
        return std::pow (2.0, semis / 12.0);
    }

    void finish()
    {
        env.reset();
        note.reset();          // never frees memory: the release pool still holds it
        clearCurrentNote();
    }

    AutoSumProcessor& proc;
    std::shared_ptr<const autosum::Rendered> note;
    juce::ADSR env;
    double pos = 0.0, baseIncrement = 1.0, bend = 1.0;
    double groovePos = 0.0, grooveInc = 0.0;
    float level = 1.0f;
    bool loop = true;
};
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout AutoSumProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 0) + " %"; });
    auto ms  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
               { return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (v, 0) + " ms"; });
    auto sec = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; });
    auto db  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Essence", "Time-lapse", "Scan" }, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lock", 1 }, "Harmonic lock", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 60.0f, pct));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lockTo", 1 }, "Lock to", StringArray { "The song's own notes", "The song's main chord", "C (always in tune)" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "focus", 1 }, "Focus", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "motion", 1 }, "Motion", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "motionTime", 1 }, "Motion time", NormalisableRange<float> (3.0f, 30.0f, 0.1f, 0.6f), 9.0f, sec));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pulse", 1 }, "Pulse", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, pct));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "length", 1 }, "Length", NormalisableRange<float> (0.1f, 30.0f, 0.01f, 0.3f), 1.0f, sec));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "grain", 1 }, "Grain size", NormalisableRange<float> (10.0f, 250.0f, 1.0f), 60.0f, ms));
    const StringArray directions { "Forward", "Backward", "Ping-pong" };
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "density", 1 }, "Density", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 38.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "scatter", 1 }, "Scatter", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, pct));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "tlDirection", 1 }, "Time-lapse direction", directions, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tlWidth", 1 }, "Time-lapse width", NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tlPulse", 1 }, "Time-lapse pulse", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, pct));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "buildOn", 1 }, "Build on",
                StringArray { "The song's key", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scanDirection", 1 }, "Scan direction", directions, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "glide", 1 }, "Glide", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "scanWidth", 1 }, "Scan width", NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, pct));

    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "bright", 1 }, "Brightness", 1, 120, 40));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "scanTime", 1 }, "Scan time", NormalisableRange<float> (0.5f, 30.0f, 0.1f, 0.4f), 4.0f, sec));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "follow", 1 }, "Follow the song's volume", true));

    auto pos = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 0) + " %"; });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "useSection", 1 }, "Section", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "selStart", 1 }, "Section start", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 0.0f, pos));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "selEnd", 1 }, "Section end", NormalisableRange<float> (0.0f, 1.0f, 0.0001f), 1.0f, pos));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (1.0f, 2000.0f, 1.0f, 0.3f), 10.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay", NormalisableRange<float> (1.0f, 4000.0f, 1.0f, 0.3f), 300.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sustain", 1 }, "Sustain", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (10.0f, 4000.0f, 1.0f, 0.3f), 500.0f, ms));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 }, "Sustain while held", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f, 0.1f), -3.0f, db));
    return layout;
}

AutoSumProcessor::AutoSumProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AutoSumState", createLayout())
{
    modeParam     = apvts.getRawParameterValue ("mode");
    lockParam     = apvts.getRawParameterValue ("lock");
    lockToParam   = apvts.getRawParameterValue ("lockTo");
    focusParam    = apvts.getRawParameterValue ("focus");
    widthParam    = apvts.getRawParameterValue ("width");
    motionParam   = apvts.getRawParameterValue ("motion");
    motionTimeParam = apvts.getRawParameterValue ("motionTime");
    pulseParam    = apvts.getRawParameterValue ("pulse");
    densityParam  = apvts.getRawParameterValue ("density");
    scatterParam  = apvts.getRawParameterValue ("scatter");
    tlDirectionParam = apvts.getRawParameterValue ("tlDirection");
    tlWidthParam  = apvts.getRawParameterValue ("tlWidth");
    tlPulseParam  = apvts.getRawParameterValue ("tlPulse");
    buildOnParam  = apvts.getRawParameterValue ("buildOn");
    scanDirectionParam = apvts.getRawParameterValue ("scanDirection");
    glideParam    = apvts.getRawParameterValue ("glide");
    scanWidthParam = apvts.getRawParameterValue ("scanWidth");
    lengthParam   = apvts.getRawParameterValue ("length");
    grainParam    = apvts.getRawParameterValue ("grain");
    brightParam   = apvts.getRawParameterValue ("bright");
    scanParam     = apvts.getRawParameterValue ("scanTime");
    followParam   = apvts.getRawParameterValue ("follow");
    attackParam   = apvts.getRawParameterValue ("attack");
    decayParam    = apvts.getRawParameterValue ("decay");
    sustainParam  = apvts.getRawParameterValue ("sustain");
    releaseParam  = apvts.getRawParameterValue ("release");
    loopParam     = apvts.getRawParameterValue ("loop");
    gainParam     = apvts.getRawParameterValue ("gain");
    useSectionParam = apvts.getRawParameterValue ("useSection");
    selStartParam = apvts.getRawParameterValue ("selStart");
    selEndParam   = apvts.getRawParameterValue ("selEnd");

    formatManager.registerBasicFormats();

    for (int i = 0; i < 16; ++i) synth.addVoice (new SumVoice (*this));
    synth.addSound (new SumSound());

    renderThread.startThread();
    startTimer (500);
}

AutoSumProcessor::~AutoSumProcessor()
{
    stopTimer();
    renderThread.stopThread (3000);
}

bool AutoSumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void AutoSumProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
}

void AutoSumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    {
        const juce::SpinLock::ScopedTryLockType lock (noteLock);
        if (lock.isLocked() && audioNote != currentNote)
            audioNote = currentNote;
    }

    buffer.clear();
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());

    // Ramp between blocks so automating Output doesn't crackle.
    const float target = juce::Decibels::decibelsToGain (gainParam->load());
    if (lastGain < 0.0f) lastGain = target;
    buffer.applyGainRamp (0, buffer.getNumSamples(), lastGain, target);
    lastGain = target;
}

//==============================================================================
void AutoSumProcessor::loadSong (const juce::File& file)
{
    std::lock_guard<std::mutex> g (fileMutex);
    pendingFile = file;
}

bool AutoSumProcessor::hasPendingFile() const
{
    std::lock_guard<std::mutex> g (fileMutex);
    return pendingFile.getFullPathName().isNotEmpty();
}

bool AutoSumProcessor::readSong (const juce::File& file)
{
    setStatus ("Reading " + file.getFileName() + "...");
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
    {
        setStatus ("Couldn't open " + file.getFileName() + ". Try a WAV, AIFF or MP3.");
        return false;
    }

    const auto maxSamples = (juce::int64) (kMaxSongSeconds * reader->sampleRate);
    const int numSamples  = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    const int numChans    = (int) juce::jlimit (1u, 2u, reader->numChannels);
    if (numSamples < 1024)
    {
        setStatus (file.getFileName() + " is too short.");
        return false;
    }

    // Read in chunks straight into the engine's buffers: no second full-size copy, and
    // loading stops if the plugin closes or another song is dropped meanwhile.
    std::vector<std::vector<float>> chans ((size_t) numChans, std::vector<float> ((size_t) numSamples));
    const int chunk = 1 << 16;
    juce::AudioBuffer<float> buf (numChans, chunk);
    for (int done = 0; done < numSamples; done += chunk)
    {
        if (renderThread.threadShouldExit() || hasPendingFile()) return false;
        const int n = juce::jmin (chunk, numSamples - done);
        reader->read (&buf, 0, n, (juce::int64) done, true, numChans > 1);
        for (int c = 0; c < numChans; ++c)
            std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + n, chans[(size_t) c].begin() + done);
    }

    engine.setSource (std::move (chans), reader->sampleRate);
    songSeconds = engine.getSourceSeconds();
    songChannels = numChans;

    auto peaks = std::make_shared<const autosum::Peaks> (engine.getSourcePeaks (1024));
    {
        std::lock_guard<std::mutex> g (uiMutex);
        songName = file.getFileNameWithoutExtension();
        songPath = file.getFullPathName();
        sourcePeaks = std::move (peaks);
    }
    return true;
}

autosum::Settings AutoSumProcessor::readSettings() const
{
    autosum::Settings s;
    s.mode         = (autosum::Mode) juce::jlimit (0, 2, (int) modeParam->load());
    s.lock         = lockParam->load() / 100.0f;
    s.lockTo       = (autosum::LockTo) juce::jlimit (0, 2, (int) lockToParam->load());
    s.focus        = focusParam->load() / 100.0f;
    s.width        = widthParam->load() / 100.0f;
    s.motion       = motionParam->load() / 100.0f;
    s.motionSec    = motionTimeParam->load();
    s.lengthSec    = lengthParam->load();
    s.grainMs      = grainParam->load();
    s.density      = densityParam->load() / 100.0f;
    s.scatter      = scatterParam->load() / 100.0f;
    s.tlDirection  = (autosum::Direction) juce::jlimit (0, 2, (int) tlDirectionParam->load());
    s.tlWidth      = tlWidthParam->load() / 100.0f;
    s.buildOn      = juce::jlimit (0, 12, (int) buildOnParam->load()) - 1;
    s.scanDirection = (autosum::Direction) juce::jlimit (0, 2, (int) scanDirectionParam->load());
    s.glide        = glideParam->load() / 100.0f;
    s.scanWidth    = scanWidthParam->load() / 100.0f;
    s.brightness   = (int) brightParam->load();
    s.scanSec      = scanParam->load();
    s.followVolume = followParam->load() > 0.5f;
    const bool useSection = useSectionParam->load() > 0.5f;
    s.selStart     = useSection ? selStartParam->load() : 0.0f;
    s.selEnd       = useSection ? selEndParam->load()   : 1.0f;
    return s;
}

void AutoSumProcessor::renderLoop()
{
    autosum::Settings lastRendered;
    bool haveRendered = false;

    while (! renderThread.threadShouldExit())
    {
        renderThread.wait (50);

        juce::File file;
        {
            std::lock_guard<std::mutex> g (fileMutex);
            file = pendingFile;
            pendingFile = juce::File();
        }
        if (file.getFullPathName().isNotEmpty() && readSong (file))
            haveRendered = false;

        if (! engine.hasSource()) continue;

        auto s = readSettings();
        if (haveRendered && s == lastRendered) continue;

        // Wait until the knobs stop moving for a moment.
        for (;;)
        {
            renderThread.wait (150);
            if (renderThread.threadShouldExit()) return;
            const auto s2 = readSettings();
            if (s2 == s) break;
            s = s2;
        }

        setStatus ("Summing...");
        autosum::Rendered r;
        auto abort = [&] { return renderThread.threadShouldExit() || readSettings() != s || hasPendingFile(); };
        if (engine.render (s, r, abort))
        {
            publish (std::move (r));
            lastRendered = s;
            haveRendered = true;
            setStatus ("Ready. Play it from your keyboard or MIDI.");
        }
    }
}

void AutoSumProcessor::publish (autosum::Rendered&& r)
{
    auto note = std::make_shared<const autosum::Rendered> (std::move (r));
    {
        std::lock_guard<std::mutex> g (poolMutex);
        releasePool.push_back (note);
    }
    const juce::SpinLock::ScopedLockType lock (noteLock);
    currentNote = std::move (note);
}

void AutoSumProcessor::timerCallback()
{
    std::shared_ptr<const autosum::Rendered> current;
    {
        const juce::SpinLock::ScopedLockType lock (noteLock);
        current = currentNote;
    }
    std::lock_guard<std::mutex> g (poolMutex);
    releasePool.erase (std::remove_if (releasePool.begin(), releasePool.end(),
                                       [&] (const auto& n) { return n != current && n.use_count() == 1; }),
                       releasePool.end());
}

//==============================================================================
juce::String AutoSumProcessor::getSongName() const { std::lock_guard<std::mutex> g (uiMutex); return songName; }
juce::String AutoSumProcessor::getStatus() const   { std::lock_guard<std::mutex> g (uiMutex); return status; }
void AutoSumProcessor::setStatus (const juce::String& s) { std::lock_guard<std::mutex> g (uiMutex); status = s; }

std::shared_ptr<const autosum::Peaks> AutoSumProcessor::getSourcePeaksForUI() const
{
    std::lock_guard<std::mutex> g (uiMutex);
    return sourcePeaks;
}

std::shared_ptr<const autosum::Rendered> AutoSumProcessor::getNoteForUI() const
{
    const juce::SpinLock::ScopedLockType lock (noteLock);
    return currentNote;
}

//==============================================================================
void AutoSumProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        std::lock_guard<std::mutex> g (uiMutex);
        state.setProperty ("songPath", songPath, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AutoSumProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);

    const juce::String path = state.getProperty ("songPath").toString();
    if (path.isEmpty()) return;
    const juce::File f (path);
    if (f.existsAsFile())
    {
        loadSong (f);
    }
    else
    {
        // Keep the path, so saving the project again doesn't lose it.
        {
            std::lock_guard<std::mutex> g (uiMutex);
            songPath = path;
            songName = f.getFileNameWithoutExtension();
        }
        setStatus ("Couldn't find " + f.getFileName() + ". Open it again to restore this sound.");
    }
}

juce::AudioProcessorEditor* AutoSumProcessor::createEditor()
{
    return new AutoSumEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AutoSumProcessor();
}
