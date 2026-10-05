#pragma once
// AutoSum: DSP core.
// Pure C++17, no JUCE dependency, so it can be tested on its own.
// All heavy work happens here on a background thread, never on the audio thread.

#include <functional>
#include <vector>

namespace autosum
{
// Logic calls MIDI note 60 "C3". Essence and Time-lapse notes are rendered so that
// C3 plays the song at its original pitch/speed.
constexpr double kPlayRootHz = 261.6255653005986; // MIDI 60

enum class Mode   { Essence = 0, TimeLapse = 1, Scan = 2 };
enum class LockTo { Song = 0, Chord = 1, C = 2 };
enum class Direction { Forward = 0, Backward = 1, PingPong = 2 };

struct Settings
{
    Mode   mode         = Mode::Essence;

    // Essence
    float  lock         = 0.6f;   // 0..1, pull toward pitches
    LockTo lockTo       = LockTo::Song;
    float  focus        = 0.7f;   // 0 = overall sound of the mix, 1 = only the notes that keep returning
    float  width        = 1.0f;   // 0 = mono, 1 = the song's own stereo, 2 = twice as wide
    float  motion       = 0.0f;   // 0 = static, 1 = follows the song's sections fully
    float  motionSec    = 9.0f;   // time to travel through the song while a key is held

    // Time-lapse
    float  lengthSec    = 1.0f;   // clamped to the section's own length (1:1)
    float  grainMs      = 60.0f;
    float  density      = 0.38f;  // 0 = sparse, choppy grains; 1 = many overlapping, smooth
    float  scatter      = 0.0f;   // 0 = grains in order; 1 = read from scattered points
    Direction tlDirection = Direction::Forward;
    float  tlWidth      = 1.0f;   // 0 = mono, 1 = the song's own stereo, 2 = twice as wide

    // Scan
    int    buildOn      = -1;     // -1 = the section's key, 0..11 = that note (0 = C)
    Direction scanDirection = Direction::Forward;
    int    brightness   = 40;     // harmonics kept
    float  scanSec      = 4.0f;   // time to travel through the song
    float  glide        = 1.0f;   // 1 = slices blend smoothly; 0 = steps from slice to slice
    float  scanWidth    = 1.0f;
    bool   followVolume = true;

    // Highlighted section of the song, 0 to 1 (all modes)
    float  selStart     = 0.0f;
    float  selEnd       = 1.0f;

    bool operator== (const Settings& o) const
    {
        return mode == o.mode && lock == o.lock && lockTo == o.lockTo && focus == o.focus
            && width == o.width && motion == o.motion && motionSec == o.motionSec
            && lengthSec == o.lengthSec && grainMs == o.grainMs && brightness == o.brightness
            && scanSec == o.scanSec && followVolume == o.followVolume
            && density == o.density && scatter == o.scatter && tlDirection == o.tlDirection
            && tlWidth == o.tlWidth && buildOn == o.buildOn && scanDirection == o.scanDirection
            && glide == o.glide && scanWidth == o.scanWidth
            && selStart == o.selStart && selEnd == o.selEnd;
    }
    bool operator!= (const Settings& o) const { return ! (*this == o); }
};

struct Peaks
{
    std::vector<float> mn, mx;
};

struct Rendered
{
    std::vector<float> left, right;
    double sampleRate  = 44100.0;
    double rootHz      = kPlayRootHz;  // frequency at which the buffer plays unshifted
    bool   loopable    = true;
    int    originalKey = 60;           // the MIDI key that plays the song at its original pitch
    Peaks  peaks;                      // for drawing

    // Groove of the section, one bar long, applied live by the voice (Essence's Pulse).
    std::vector<float> groove;         // kGrooveSteps values, 0..1, strongest step first
    double barSeconds   = 2.0;
    double bpm          = 0.0;         // 0 when no steady tempo was found
    bool   pulseAllowed = false;        // Essence and Time-lapse
    Mode   mode         = Mode::Essence;
};

constexpr int kGrooveSteps = 32;       // per bar of 4 beats

Peaks computePeaks (const std::vector<const std::vector<float>*>& chans, int columns);

class Engine
{
public:
    using AbortFn = std::function<bool()>;

    // chans: 1 or 2 channels of equal length (moved in, never copied)
    void setSource (std::vector<std::vector<float>> chans, double sampleRate);
    bool hasSource() const { return ! source.empty() && ! source[0].empty(); }
    double getSourceSeconds() const { return hasSource() ? (double) source[0].size() / sourceRate : 0.0; }
    Peaks  getSourcePeaks (int columns) const;

    // Returns false if aborted (out is then left untouched).
    bool render (const Settings& s, Rendered& out, const AbortFn& shouldAbort);

    static constexpr int kSections = 8;   // Motion travels through this many parts of the section

private:
    // Spectral analysis of the selected range, split into kSections parts. Magnitudes on an N-point grid.
    struct Analysis
    {
        int N = 0;
        std::vector<std::vector<double>> raw;    // [section][bin] average magnitude of the mid (L+R)/2
        std::vector<std::vector<double>> ratio;  // [section][bin] how far each bin stands above its neighbours, averaged frame by frame
        std::vector<std::vector<double>> side;   // [section][bin] average magnitude of the side (L-R)/2
        std::vector<double> rawAll, ratioAll, sideAll;
    };
    struct Groove
    {
        std::vector<float> groove;
        double barSeconds = 2.0, bpm = 0.0;
    };
    struct ScanPrep
    {
        int P = 0, K = 0, H = 0, rootMidi = 48;
        std::vector<double> cosT, sinT;
        // frames[k][ch] -> {cr, ci} per harmonic
        std::vector<std::vector<std::vector<double>>> cr, ci;
    };

    bool analyse (const AbortFn&);
    bool findGroove (Groove&, const AbortFn&) const;
    bool ensureGroove (const AbortFn&);
    bool prepareScan (int rootPitchClass, const AbortFn&);
    int  strongestPitchClass() const;

    bool renderEssence  (const Settings&, Rendered&, const AbortFn&);
    bool renderTimeLapse(const Settings&, Rendered&, const AbortFn&);
    bool renderScan     (const Settings&, Rendered&, const AbortFn&);

    float midAt (size_t i) const  { return 0.5f * (source[0][i] + source[1][i]); }
    float sideAt (size_t i) const { return 0.5f * (source[0][i] - source[1][i]); }

    std::vector<std::vector<float>> source; // always 2 channels after setSource
    double sourceRate = 44100.0;

    bool haveAnalysis = false;  Analysis an;
    bool haveScan     = false;  ScanPrep scan;
    bool haveGroove   = false;  Groove grv;

    // Only this part of the song is summed (samples). Changing it clears the caches.
    size_t rangeA = 0, rangeB = 0;
};

} // namespace autosum
