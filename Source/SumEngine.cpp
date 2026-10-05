#include "SumEngine.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace autosum
{
namespace
{
constexpr double kTwoPi = 6.283185307179586;

void fft (std::vector<double>& re, std::vector<double>& im, bool inverse)
{
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = kTwoPi / (double) len * (inverse ? 1.0 : -1.0);
        const double wr = std::cos (ang), wi = std::sin (ang);
        const size_t half = len >> 1;
        for (size_t i = 0; i < n; i += len)
        {
            double cr = 1.0, ci = 0.0;
            for (size_t k = 0; k < half; ++k)
            {
                const size_t a = i + k, b = a + half;
                const double xr = re[b] * cr - im[b] * ci;
                const double xi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - xr;  im[b] = im[a] - xi;
                re[a] += xr;         im[a] += xi;
                const double t = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = t;
            }
        }
    }
    if (inverse)
        for (size_t i = 0; i < n; ++i) { re[i] /= (double) n; im[i] /= (double) n; }
}

std::vector<double> hann (int n)
{
    std::vector<double> w ((size_t) n);
    for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * i / (n - 1));
    return w;
}

void normalise (std::vector<float>& l, std::vector<float>& r, float peak = 0.89f)
{
    float m = 0.0f;
    for (float v : l) m = std::max (m, std::abs (v));
    for (float v : r) m = std::max (m, std::abs (v));
    if (m <= 0.0f) return;
    const float g = peak / m;
    for (float& v : l) v *= g;
    for (float& v : r) v *= g;
}

// Smooth spectral envelope: the average over about a third of an octave around each bin.
std::vector<double> smoothEnvelope (const std::vector<double>& mag)
{
    const int K = (int) mag.size() - 1;
    std::vector<double> pre ((size_t) K + 2, 0.0);
    for (int k = 0; k <= K; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + mag[(size_t) k];
    std::vector<double> env ((size_t) K + 1, 0.0);
    for (int k = 1; k <= K; ++k)
    {
        const int lo = std::max (1, (int) std::floor (k / 1.122));
        const int hi = std::min (K, (int) std::ceil (k * 1.122));
        env[(size_t) k] = (pre[(size_t) hi + 1] - pre[(size_t) lo]) / (double) (hi - lo + 1);
    }
    return env;
}

// The "notes" view of a spectrum: its overall tonal balance, times how strongly each bin
// stood out from its neighbours frame by frame (squared to sharpen).
std::vector<double> notesOf (const std::vector<double>& raw, const std::vector<double>& ratio)
{
    const auto env = smoothEnvelope (raw);
    std::vector<double> out (raw.size(), 0.0);
    for (size_t k = 0; k < raw.size(); ++k) out[k] = env[k] * ratio[k] * ratio[k];
    return out;
}

// Geometric blend: a at t = 0, b at t = 1.
std::vector<double> blend (const std::vector<double>& a, const std::vector<double>& b, double t)
{
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    std::vector<double> out (a.size());
    for (size_t k = 0; k < a.size(); ++k)
        out[k] = std::pow (std::max (a[k], 1e-12), 1.0 - t) * std::pow (std::max (b[k], 1e-12), t);
    return out;
}

// How strongly each of the 12 pitch classes is present.
std::vector<double> chromaOf (const std::vector<double>& mag, int N, double sr)
{
    std::vector<double> c (12, 0.0);
    for (int k = 1; k <= N / 2; ++k)
    {
        const double f = k * sr / N;
        if (f < 55.0 || f > 4000.0) continue;
        const int m  = (int) std::lround (12.0 * std::log2 (f / 440.0) + 69.0);
        const int pc = ((m % 12) + 12) % 12;
        c[(size_t) pc] += mag[(size_t) k] * mag[(size_t) k];
    }
    double mx = 0.0;
    for (double v : c) mx = std::max (mx, v);
    if (mx <= 0.0) mx = 1.0;
    for (double& v : c) v = std::pow (v / mx, 1.5);
    return c;
}

// Keeps the strongest 3 to 5 pitch classes (those at least half as strong as the strongest).
std::vector<double> chordOf (const std::vector<double>& chroma)
{
    std::vector<int> order (12);
    for (int i = 0; i < 12; ++i) order[(size_t) i] = i;
    std::sort (order.begin(), order.end(), [&] (int a, int b) { return chroma[(size_t) a] > chroma[(size_t) b]; });
    std::vector<double> out (12, 0.0);
    const double top = chroma[(size_t) order[0]];
    for (int i = 0; i < 5; ++i)
        if (i < 3 || chroma[(size_t) order[(size_t) i]] >= 0.5 * top)
            out[(size_t) order[(size_t) i]] = 1.0;
    return out;
}

// Where along the section to be, for progress p from 0 to 1.
double travel (Direction d, double p)
{
    switch (d)
    {
        case Direction::Backward: return 1.0 - p;
        case Direction::PingPong: return p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p;
        default:                  return p;
    }
}

// Scales the stereo image: 0 = mono, 1 = unchanged, 2 = twice as wide.
void applyWidth (std::vector<float>& l, std::vector<float>& r, float width)
{
    if (width == 1.0f) return;
    for (size_t i = 0; i < l.size(); ++i)
    {
        const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]) * width;
        l[i] = mid + side;
        r[i] = mid - side;
    }
}

std::vector<float> defaultGroove()
{
    // No steady tempo found: a gentle quarter-note swell at 120 BPM.
    std::vector<float> g ((size_t) kGrooveSteps);
    for (int i = 0; i < kGrooveSteps; ++i)
        g[(size_t) i] = (float) (0.75 + 0.25 * std::cos (kTwoPi * 4.0 * i / kGrooveSteps));
    return g;
}
} // namespace

Peaks computePeaks (const std::vector<const std::vector<float>*>& chans, int columns)
{
    Peaks p;
    p.mn.assign ((size_t) columns, 0.0f);
    p.mx.assign ((size_t) columns, 0.0f);
    if (chans.empty() || chans[0]->empty()) return p;
    const size_t n = chans[0]->size();
    for (int k = 0; k < columns; ++k)
    {
        const size_t a = (size_t) k * n / (size_t) columns;
        const size_t b = std::max (a + 1, (size_t) (k + 1) * n / (size_t) columns);
        float lo = 0.0f, hi = 0.0f;
        for (auto* c : chans)
            for (size_t i = a; i < b && i < n; ++i) { lo = std::min (lo, (*c)[i]); hi = std::max (hi, (*c)[i]); }
        p.mn[(size_t) k] = lo;
        p.mx[(size_t) k] = hi;
    }
    return p;
}

void Engine::setSource (std::vector<std::vector<float>> chans, double sampleRate)
{
    if (chans.size() == 1) chans.push_back (chans[0]);
    source = std::move (chans);
    sourceRate = sampleRate;
    haveAnalysis = false;
    haveScan = false;
    haveGroove = false;
    rangeA = rangeB = 0;
}

Peaks Engine::getSourcePeaks (int columns) const
{
    if (! hasSource()) return {};
    return computePeaks ({ &source[0], &source[1] }, columns);
}

bool Engine::render (const Settings& s, Rendered& out, const AbortFn& shouldAbort)
{
    if (! hasSource()) return false;

    const size_t n = source[0].size();
    const size_t minLen = (size_t) std::max (8192.0, sourceRate * 0.5);   // shortest usable selection
    size_t a = (size_t) (std::min (std::max (s.selStart, 0.0f), 1.0f) * n);
    size_t b = (size_t) (std::min (std::max (s.selEnd,   0.0f), 1.0f) * n);
    if (b < a) std::swap (a, b);
    if (b - a < minLen) { b = std::min (n, a + minLen); if (b - a < minLen) a = b > minLen ? b - minLen : 0; }
    if (a != rangeA || b != rangeB) { rangeA = a; rangeB = b; haveAnalysis = false; haveScan = false; haveGroove = false; }

    Rendered r;
    bool ok = false;
    switch (s.mode)
    {
        case Mode::Essence:   ok = renderEssence (s, r, shouldAbort); break;
        case Mode::TimeLapse: ok = renderTimeLapse (s, r, shouldAbort); break;
        case Mode::Scan:      ok = renderScan (s, r, shouldAbort); break;
    }
    if (! ok || shouldAbort()) return false;
    normalise (r.left, r.right);
    r.sampleRate = sourceRate;
    r.peaks = computePeaks ({ &r.left, &r.right }, 1024);
    out = std::move (r);
    return true;
}

// ---------------------------------------------------------------- Analysis

bool Engine::analyse (const AbortFn& shouldAbort)
{
    if (haveAnalysis) return true;
    const int N = 8192, K = N / 2, S = kSections;
    const auto win = hann (N);
    const size_t selLen = rangeB - rangeA;
    const size_t hop = std::max<size_t> (1024, selLen / 3000);

    using Grid = std::vector<std::vector<double>>;
    Grid P ((size_t) S, std::vector<double> ((size_t) K + 1, 0.0)), Ps = P, W = P;
    std::vector<int> frames ((size_t) S, 0);
    std::vector<double> wsum ((size_t) S, 0.0);
    std::vector<double> re ((size_t) N), im ((size_t) N), pm ((size_t) K + 1), ps ((size_t) K + 1),
                        mag ((size_t) K + 1), pre ((size_t) K + 2);
    int count = 0;

    auto doFrame = [&] (size_t off)
    {
        // Mid in the real part, side in the imaginary part: one FFT gives both spectra.
        for (int i = 0; i < N; ++i)
        {
            const size_t idx = rangeA + off + (size_t) i;
            const bool in = idx < rangeB;
            re[(size_t) i] = in ? midAt (idx)  * win[(size_t) i] : 0.0;
            im[(size_t) i] = in ? sideAt (idx) * win[(size_t) i] : 0.0;
        }
        fft (re, im, false);
        double energy = 0.0;
        for (int k = 0; k <= K; ++k)
        {
            const size_t nk = (size_t) ((N - k) & (N - 1));
            const double a = re[(size_t) k], b = im[(size_t) k], c = re[nk], d = im[nk];
            pm[(size_t) k] = ((a + c) * (a + c) + (b - d) * (b - d)) * 0.25;
            ps[(size_t) k] = ((b + d) * (b + d) + (a - c) * (a - c)) * 0.25;
            mag[(size_t) k] = std::sqrt (pm[(size_t) k]);
            energy += pm[(size_t) k];
        }
        const double centre = (double) off + N * 0.5;
        const int s = std::min (S - 1, (int) (centre / (double) selLen * S));
        for (int k = 0; k <= K; ++k) { P[(size_t) s][(size_t) k] += pm[(size_t) k]; Ps[(size_t) s][(size_t) k] += ps[(size_t) k]; }
        ++frames[(size_t) s];

        if (energy > 1e-9)
        {
            // How far each bin stands above its neighbours in this frame. A note that keeps
            // returning piles up here; a drum hit (broadband) stays close to 1 everywhere.
            for (int k = 0; k <= K; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + mag[(size_t) k];
            const double wgt = std::sqrt (energy);
            for (int k = 1; k <= K; ++k)
            {
                const int lo = std::max (1, (int) std::floor (k / 1.122));
                const int hi = std::min (K, (int) std::ceil (k * 1.122));
                const double env = (pre[(size_t) hi + 1] - pre[(size_t) lo]) / (double) (hi - lo + 1);
                if (env > 0.0) { const double rr = mag[(size_t) k] / env; W[(size_t) s][(size_t) k] += wgt * rr * rr; }
            }
            wsum[(size_t) s] += wgt;
        }
        ++count;
    };

    for (size_t off = 0; off + (size_t) N <= selLen; off += hop)
    {
        doFrame (off);
        if ((count & 63) == 0 && shouldAbort()) return false;
    }
    if (count == 0) doFrame (0);

    Analysis a;
    a.N = N;
    auto finish = [K] (const std::vector<double>& p, const std::vector<double>& pside, const std::vector<double>& w,
                       int f, double ws, std::vector<double>& raw, std::vector<double>& side, std::vector<double>& ratio)
    {
        raw.assign ((size_t) K + 1, 0.0);
        side.assign ((size_t) K + 1, 0.0);
        ratio.assign ((size_t) K + 1, 1.0);
        for (int k = 0; k <= K; ++k)
        {
            if (f > 0) { raw[(size_t) k] = std::sqrt (p[(size_t) k] / f); side[(size_t) k] = std::sqrt (pside[(size_t) k] / f); }
            if (ws > 0.0) ratio[(size_t) k] = std::sqrt (w[(size_t) k] / ws);
        }
    };

    std::vector<double> Pt ((size_t) K + 1, 0.0), Pst = Pt, Wt = Pt;
    int ft = 0; double wt = 0.0;
    for (int s = 0; s < S; ++s)
    {
        for (int k = 0; k <= K; ++k)
        {
            Pt[(size_t) k]  += P[(size_t) s][(size_t) k];
            Pst[(size_t) k] += Ps[(size_t) s][(size_t) k];
            Wt[(size_t) k]  += W[(size_t) s][(size_t) k];
        }
        ft += frames[(size_t) s];
        wt += wsum[(size_t) s];
    }
    finish (Pt, Pst, Wt, ft, wt, a.rawAll, a.sideAll, a.ratioAll);

    a.raw.resize ((size_t) S); a.side.resize ((size_t) S); a.ratio.resize ((size_t) S);
    for (int s = 0; s < S; ++s)
    {
        if (frames[(size_t) s] == 0) { a.raw[(size_t) s] = a.rawAll; a.side[(size_t) s] = a.sideAll; a.ratio[(size_t) s] = a.ratioAll; }
        else finish (P[(size_t) s], Ps[(size_t) s], W[(size_t) s], frames[(size_t) s], wsum[(size_t) s],
                     a.raw[(size_t) s], a.side[(size_t) s], a.ratio[(size_t) s]);
    }

    an = std::move (a);
    haveAnalysis = true;
    return true;
}

// Finds the section's tempo and its average loudness pattern over one bar.
bool Engine::ensureGroove (const AbortFn& shouldAbort)
{
    if (haveGroove) return true;
    Groove g;
    if (! findGroove (g, shouldAbort)) return false;
    grv = std::move (g);
    haveGroove = true;
    return true;
}

bool Engine::findGroove (Groove& a, const AbortFn& shouldAbort) const
{
    a.groove = defaultGroove();
    a.barSeconds = 2.0;
    a.bpm = 0.0;

    const int hopG = 512;
    const double fr = sourceRate / hopG;              // envelope frames per second
    const size_t selLen = rangeB - rangeA;
    const size_t nH = selLen / (size_t) hopG;
    if ((double) nH < fr * 6.0) return true;          // under about 6 s: too short to find a tempo

    std::vector<double> env (nH), onset (nH, 0.0);
    double prevHf = 0.0;
    float prev = midAt (rangeA);
    for (size_t h = 0; h < nH; ++h)
    {
        double e = 0.0, d = 0.0;
        for (int i = 0; i < hopG; ++i)
        {
            const float v = midAt (rangeA + h * (size_t) hopG + (size_t) i);
            e += (double) v * v;
            d += (double) (v - prev) * (v - prev);
            prev = v;
        }
        env[h] = std::sqrt (e / hopG);
        const double hf = std::log (std::sqrt (d / hopG) + 1e-5);
        if (h > 0) onset[h] = std::max (0.0, hf - prevHf);
        prevHf = hf;
        if ((h & 4095) == 0 && shouldAbort()) return false;
    }

    double mean = 0.0;
    for (double v : onset) mean += v;
    mean /= (double) nH;
    std::vector<double> o (nH);
    for (size_t h = 0; h < nH; ++h) o[h] = onset[h] - mean;

    // Autocorrelation over 60 to 180 BPM, gently preferring tempos near 120.
    const int lagMin = (int) std::floor (fr * 60.0 / 180.0), lagMax = (int) std::ceil (fr * 60.0 / 60.0);
    std::vector<double> ac ((size_t) lagMax + 2, 0.0);
    double ac0 = 0.0;
    for (size_t h = 0; h < nH; ++h) ac0 += o[h] * o[h];
    ac0 /= (double) nH;
    if (ac0 <= 0.0) return true;
    for (int L = lagMin - 1; L <= lagMax + 1; ++L)
    {
        double sum = 0.0;
        for (size_t h = 0; h + (size_t) L < nH; ++h) sum += o[h] * o[h + (size_t) L];
        ac[(size_t) L] = sum / (double) (nH - (size_t) L);
    }
    if (shouldAbort()) return false;

    int best = -1; double bestScore = 0.0;
    for (int L = lagMin; L <= lagMax; ++L)
    {
        const double bpm = 60.0 * fr / L;
        const double oct = std::log2 (bpm / 120.0);
        const double score = ac[(size_t) L] * std::exp (-0.5 * oct * oct);
        if (score > bestScore) { bestScore = score; best = L; }
    }
    // No steady beat. Measured: random noise scores up to about 0.08, real beats 0.65 or more.
    if (best < 0 || ac[(size_t) best] / ac0 < 0.25) return true;

    double beat = best;
    {
        const double y0 = ac[(size_t) best - 1], y1 = ac[(size_t) best], y2 = ac[(size_t) best + 1];
        const double den = y0 - 2.0 * y1 + y2;
        if (den < 0.0) beat += std::max (-0.5, std::min (0.5, 0.5 * (y0 - y2) / den));
    }

    // Refine the bar length so the folded pattern is as sharp as possible.
    auto fold = [&] (const std::vector<double>& x, double barHops, std::vector<double>& bins)
    {
        bins.assign ((size_t) kGrooveSteps, 0.0);
        std::vector<int> cnt ((size_t) kGrooveSteps, 0);
        for (size_t h = 0; h < nH; ++h)
        {
            const double ph = std::fmod ((double) h, barHops) / barHops;
            const int b = std::min (kGrooveSteps - 1, (int) (ph * kGrooveSteps));
            bins[(size_t) b] += x[h];
            ++cnt[(size_t) b];
        }
        for (int b = 0; b < kGrooveSteps; ++b) if (cnt[(size_t) b] > 0) bins[(size_t) b] /= cnt[(size_t) b];
    };
    auto variance = [] (const std::vector<double>& v)
    {
        double m = 0.0, q = 0.0;
        for (double x : v) m += x;
        m /= (double) v.size();
        for (double x : v) q += (x - m) * (x - m);
        return q / (double) v.size();
    };

    double bar = 4.0 * beat, bestVar = -1.0;
    std::vector<double> bins;
    for (int i = -40; i <= 40; ++i)
    {
        const double cand = 4.0 * beat * (1.0 + i * 0.0005);
        fold (onset, cand, bins);
        const double v = variance (bins);
        if (v > bestVar) { bestVar = v; bar = cand; }
        if ((i & 15) == 0 && shouldAbort()) return false;
    }

    std::vector<double> ge, go;
    fold (env, bar, ge);
    fold (onset, bar, go);
    auto minmax = [] (std::vector<double>& v)
    {
        const auto [lo, hi] = std::minmax_element (v.begin(), v.end());
        const double l = *lo, range = *hi - *lo;
        for (double& x : v) x = range > 0.0 ? (x - l) / range : 1.0;
    };
    minmax (ge);
    minmax (go);
    std::vector<double> g ((size_t) kGrooveSteps), sm ((size_t) kGrooveSteps);
    for (int i = 0; i < kGrooveSteps; ++i) g[(size_t) i] = 0.5 * ge[(size_t) i] + 0.5 * go[(size_t) i];
    for (int i = 0; i < kGrooveSteps; ++i)
        sm[(size_t) i] = 0.25 * g[(size_t) ((i + kGrooveSteps - 1) % kGrooveSteps)] + 0.5 * g[(size_t) i]
                       + 0.25 * g[(size_t) ((i + 1) % kGrooveSteps)];
    minmax (sm);
    const int peak = (int) (std::max_element (sm.begin(), sm.end()) - sm.begin());   // start on the strongest hit
    for (int i = 0; i < kGrooveSteps; ++i) a.groove[(size_t) i] = (float) sm[(size_t) ((i + peak) % kGrooveSteps)];

    a.barSeconds = bar / fr;
    a.bpm = 60.0 * fr / beat;
    return true;
}

int Engine::strongestPitchClass() const
{
    const auto chroma = chromaOf (notesOf (an.rawAll, an.ratioAll), an.N, sourceRate);
    return (int) (std::max_element (chroma.begin(), chroma.end()) - chroma.begin());
}

// ---------------------------------------------------------------- Essence

bool Engine::renderEssence (const Settings& s, Rendered& r, const AbortFn& shouldAbort)
{
    if (! analyse (shouldAbort)) return false;
    const int N = an.N;
    const int M = 131072, half = M / 2;
    const double sr = sourceRate;
    const bool moving = s.motion > 0.001f;
    const int S = moving ? kSections : 1;
    const double focus = std::min (1.0f, std::max (0.0f, s.focus));
    const double wid = 1.2 + kPlayRootHz * 0.004;   // Hz either side of each harmonic of C (Lock to C)

    std::vector<std::vector<float>> midBuf ((size_t) S), sideBuf ((size_t) S);
    std::vector<double> target ((size_t) half + 1), sideTarget ((size_t) half + 1);

    for (int sec = 0; sec < S; ++sec)
    {
        const auto raw   = moving ? blend (an.rawAll,   an.raw[(size_t) sec],   s.motion) : an.rawAll;
        const auto ratio = moving ? blend (an.ratioAll, an.ratio[(size_t) sec], s.motion) : an.ratioAll;
        const auto side  = moving ? blend (an.sideAll,  an.side[(size_t) sec],  s.motion) : an.sideAll;

        // Focus: from the overall sound of the mix (raw) to only the notes that keep returning.
        const auto notes = notesOf (raw, ratio);
        const auto mag   = blend (raw, notes, focus);

        const auto chroma  = chromaOf (notes, N, sr);
        const auto weights = s.lockTo == LockTo::Chord ? chordOf (chroma) : chroma;

        // The song's own stereo: side level relative to mid, per region of the spectrum.
        const auto rawEnv = smoothEnvelope (raw), sideEnv = smoothEnvelope (side);
        std::vector<double> sideRatio (rawEnv.size(), 0.0);
        for (size_t k = 0; k < rawEnv.size(); ++k)
            sideRatio[k] = rawEnv[k] > 0.0 ? std::min (1.5, sideEnv[k] / rawEnv[k]) : 0.0;

        const int K = N / 2;
        for (int j = 1; j < half; ++j)
        {
            const double f = j * sr / M, x = (double) j * N / M;
            const int i0 = (int) x;
            const double fr = x - i0;
            const auto at = [&] (const std::vector<double>& v)
            { return v[(size_t) std::min (i0, K)] * (1.0 - fr) + v[(size_t) std::min (i0 + 1, K)] * fr; };
            const double m = at (mag);
            double w = 0.0;
            if (s.lockTo == LockTo::C)
            {
                const long h = std::lround (f / kPlayRootHz);
                if (h >= 1) { const double d = f - (double) h * kPlayRootHz; w = std::exp (-0.5 * (d / wid) * (d / wid)); }
            }
            else if (f >= 40.0)
            {
                const double midi = 12.0 * std::log2 (f / 440.0) + 69.0;
                const long nn = std::lround (midi);
                const double dev = (midi - (double) nn) * 100.0; // cents
                w = weights[(size_t) (((nn % 12) + 12) % 12)] * std::exp (-0.5 * (dev / 9.0) * (dev / 9.0));
            }
            const double t = m * ((1.0 - s.lock) + s.lock * w);
            target[(size_t) j] = t;
            sideTarget[(size_t) j] = t * s.width * at (sideRatio);
        }
        if (shouldAbort()) return false;

        std::mt19937 rng (20260922u + 7919u * (unsigned) sec); // fixed seed: same settings always give the same note
        std::uniform_real_distribution<double> phase (0.0, kTwoPi);
        for (int c = 0; c < 2; ++c)
        {
            const auto& amp = (c == 0 ? target : sideTarget);
            std::vector<double> re ((size_t) M, 0.0), im ((size_t) M, 0.0);
            for (int j = 1; j < half; ++j)
            {
                const double ph = phase (rng), a = amp[(size_t) j];
                re[(size_t) j] = a * std::cos (ph);
                im[(size_t) j] = a * std::sin (ph);
                re[(size_t) (M - j)] = re[(size_t) j];
                im[(size_t) (M - j)] = -im[(size_t) j];
            }
            fft (re, im, true);
            auto& dst = (c == 0 ? midBuf : sideBuf)[(size_t) sec];
            dst.resize ((size_t) M);
            for (int i = 0; i < M; ++i) dst[(size_t) i] = (float) re[(size_t) i];
            if (shouldAbort()) return false;
        }
    }

    if (S == 1)
    {
        r.left.resize ((size_t) M);
        r.right.resize ((size_t) M);
        for (int i = 0; i < M; ++i)
        {
            r.left[(size_t) i]  = midBuf[0][(size_t) i] + sideBuf[0][(size_t) i];
            r.right[(size_t) i] = midBuf[0][(size_t) i] - sideBuf[0][(size_t) i];
        }
    }
    else
    {
        // Travel through the sections, crossfading from each to the next, and back to the first.
        // The length is a whole number of buffers, so the loop is seamless.
        const int reps = std::max (1, (int) std::lround (s.motionSec * sr / M));
        const size_t T = (size_t) reps * (size_t) M;
        r.left.resize (T);
        r.right.resize (T);
        for (size_t t = 0; t < T; ++t)
        {
            const double p = (double) t / (double) T * S;
            const int a = (int) p % S, b = (a + 1) % S;
            const double fr = p - std::floor (p);
            const float wa = (float) std::cos (fr * kTwoPi * 0.25), wb = (float) std::sin (fr * kTwoPi * 0.25);
            const size_t i = t % (size_t) M;
            const float mid  = wa * midBuf[(size_t) a][i]  + wb * midBuf[(size_t) b][i];
            const float side = wa * sideBuf[(size_t) a][i] + wb * sideBuf[(size_t) b][i];
            r.left[t]  = mid + side;
            r.right[t] = mid - side;
        }
    }

    r.rootHz = kPlayRootHz;
    r.loopable = true;
    r.originalKey = 60;
    if (! ensureGroove (shouldAbort)) return false;
    r.groove = grv.groove;
    r.barSeconds = grv.barSeconds;
    r.bpm = grv.bpm;
    r.pulseAllowed = true;
    r.mode = Mode::Essence;
    return true;
}

// ---------------------------------------------------------------- Time-lapse

bool Engine::renderTimeLapse (const Settings& s, Rendered& r, const AbortFn& shouldAbort)
{
    const double sr = sourceRate;
    const size_t inLen = rangeB - rangeA;
    // At most the section's own length: then it plays back 1:1.
    const int outN = (int) std::min<size_t> (inLen, (size_t) std::max (64L, std::lround (s.lengthSec * sr)));
    const int g = std::min (std::max (16, (int) std::lround (s.grainMs / 1000.0 * sr)), outN);
    const double overlap = 1.5 + 6.5 * std::min (1.0f, std::max (0.0f, s.density));   // grains sounding at once
    const int hopOut = std::max (1, (int) std::lround (g / overlap));
    const int G = std::max (2, (outN - g) / hopOut + 1);
    const double span = (double) (inLen > (size_t) g ? inLen - (size_t) g : 0);
    const double spread = s.scatter * std::max (2.0 * g, 0.1 * span);              // how far grains wander
    const auto win = hann (g);
    std::mt19937 rng (20261005u);                                                  // fixed: same settings, same sound
    std::uniform_real_distribution<double> jitter (-0.5, 0.5);

    r.left.assign ((size_t) outN, 0.0f);
    r.right.assign ((size_t) outN, 0.0f);
    for (int k = 0; k < G; ++k)
    {
        const double u = travel (s.tlDirection, (double) k / (G - 1));
        const double at = std::min (span, std::max (0.0, u * span + spread * jitter (rng)));
        const size_t inPos = rangeA + (size_t) at;
        const int outPos = k * hopOut;
        for (int c = 0; c < 2; ++c)
        {
            const auto& src = source[(size_t) c];
            auto& dst = (c == 0 ? r.left : r.right);
            for (int i = 0; i < g && outPos + i < outN; ++i)
            {
                const size_t idx = inPos + (size_t) i;
                dst[(size_t) (outPos + i)] += (idx < rangeB ? src[idx] : 0.0f) * (float) win[(size_t) i];
            }
        }
        if ((k & 255) == 0 && shouldAbort()) return false;
    }
    applyWidth (r.left, r.right, s.tlWidth);
    if (! ensureGroove (shouldAbort)) return false;
    r.rootHz = kPlayRootHz;
    r.loopable = false;
    r.originalKey = 60;
    r.groove = grv.groove;
    r.barSeconds = grv.barSeconds;
    r.bpm = grv.bpm;
    r.pulseAllowed = true;
    r.mode = Mode::TimeLapse;
    return true;
}

// ---------------------------------------------------------------- Scan

bool Engine::prepareScan (int rootPitchClass, const AbortFn& shouldAbort)
{
    // Build the waveforms on the section's strongest note, or the note chosen in Build on
    // (between F#1 and F2 in Logic's naming), so they capture the song's real notes.
    int pc = rootPitchClass;
    if (pc < 0)
    {
        if (! analyse (shouldAbort)) return false;
        pc = strongestPitchClass();
    }
    const int rootMidi = 48 + ((pc + 6) % 12) - 6;
    if (haveScan && scan.rootMidi == rootMidi) return true;

    ScanPrep sp;
    sp.rootMidi = rootMidi;
    const double f0 = 440.0 * std::pow (2.0, (sp.rootMidi - 69) / 12.0);
    sp.P = (int) std::lround (sourceRate / f0);
    sp.K = 96;
    sp.H = std::min (120, sp.P / 2 - 1);
    const int P = sp.P, W = 4 * P, K = sp.K, H = sp.H;
    sp.cosT.resize ((size_t) P);
    sp.sinT.resize ((size_t) P);
    for (int i = 0; i < P; ++i) { sp.cosT[(size_t) i] = std::cos (kTwoPi * i / P); sp.sinT[(size_t) i] = std::sin (kTwoPi * i / P); }
    const auto win = hann (W);
    const size_t len = rangeB - rangeA;
    sp.cr.assign ((size_t) K, std::vector<std::vector<double>> (2, std::vector<double> ((size_t) H + 1, 0.0)));
    sp.ci = sp.cr;

    std::vector<double> A ((size_t) H + 1), B ((size_t) H + 1);
    std::vector<std::vector<double>> As (2), Bs (2);
    for (int k = 0; k < K; ++k)
    {
        const size_t pos = rangeA + (len > (size_t) W ? (size_t) ((double) k * (double) (len - (size_t) W) / (K - 1)) : 0);
        for (int c = 0; c < 2; ++c)
        {
            const auto& x = source[(size_t) c];
            for (int h = 1; h <= H; ++h)
            {
                double a = 0.0, b = 0.0;
                for (int n = 0; n < W; ++n)
                {
                    const size_t idx = pos + (size_t) n;
                    const double v = (idx < rangeB ? x[idx] : 0.0f) * win[(size_t) n];
                    const size_t t = (size_t) ((h * n) % P);
                    a += v * sp.cosT[t];
                    b += v * sp.sinT[t];
                }
                A[(size_t) h] = a; B[(size_t) h] = b;
            }
            As[(size_t) c] = A; Bs[(size_t) c] = B;
        }
        // Align every slice so its fundamental starts at the same phase (avoids cancellation when morphing).
        const double psi1 = std::atan2 (Bs[0][1] + Bs[1][1], As[0][1] + As[1][1]);
        for (int c = 0; c < 2; ++c)
            for (int h = 1; h <= H; ++h)
            {
                const double mag = std::hypot (As[(size_t) c][(size_t) h], Bs[(size_t) c][(size_t) h]);
                const double psi = std::atan2 (Bs[(size_t) c][(size_t) h], As[(size_t) c][(size_t) h]) - h * psi1;
                sp.cr[(size_t) k][(size_t) c][(size_t) h] = mag * std::cos (psi);
                sp.ci[(size_t) k][(size_t) c][(size_t) h] = mag * std::sin (psi);
            }
        if (shouldAbort()) return false;
    }
    scan = std::move (sp);
    haveScan = true;
    return true;
}

bool Engine::renderScan (const Settings& s, Rendered& r, const AbortFn& shouldAbort)
{
    if (! prepareScan (s.buildOn, shouldAbort)) return false;
    const int P = scan.P, K = scan.K;
    const int H = std::max (1, std::min (s.brightness, scan.H));

    // One band-limited cycle per slice and channel.
    std::vector<std::vector<std::vector<double>>> tables ((size_t) K, std::vector<std::vector<double>> (2, std::vector<double> ((size_t) P, 0.0)));
    for (int k = 0; k < K; ++k)
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& cyc = tables[(size_t) k][(size_t) c];
            const auto& cr = scan.cr[(size_t) k][(size_t) c];
            const auto& ci = scan.ci[(size_t) k][(size_t) c];
            for (int h = 1; h <= H; ++h)
            {
                const double a = cr[(size_t) h], b = ci[(size_t) h];
                if (a == 0.0 && b == 0.0) continue;
                for (int n = 0; n < P; ++n)
                {
                    const size_t t = (size_t) ((h * n) % P);
                    cyc[(size_t) n] += a * scan.cosT[t] + b * scan.sinT[t];
                }
            }
        }
        if (! s.followVolume)
        {
            double m = 0.0;
            for (auto& cyc : tables[(size_t) k]) for (double v : cyc) m = std::max (m, std::abs (v));
            if (m > 0.0) for (auto& cyc : tables[(size_t) k]) for (double& v : cyc) v /= m;
        }
        if ((k & 15) == 0 && shouldAbort()) return false;
    }

    // Travel through the slices in the chosen direction. Glide sets how much of each slice's
    // time is spent blending into the next: all of it (smooth), or just a few cycles (steps).
    const int R = std::max (2, (int) std::lround (s.scanSec * sourceRate / P));
    const int steps = s.scanDirection == Direction::PingPong ? 2 * K - 2 : K;   // slices visited per pass
    auto sliceAt = [&] (int i)
    {
        i %= steps;
        switch (s.scanDirection)
        {
            case Direction::Backward: return K - 1 - i;
            case Direction::PingPong: return i < K ? i : 2 * K - 2 - i;
            default:                  return i;
        }
    };
    const double repsPerStep = (double) R / steps;
    const double blend = std::min (1.0, std::max ((double) s.glide, 2.0 / std::max (1.0, repsPerStep)));

    r.left.assign ((size_t) R * (size_t) P, 0.0f);
    r.right.assign ((size_t) R * (size_t) P, 0.0f);
    for (int rep = 0; rep < R; ++rep)
    {
        const double t = (double) rep / R * steps;
        const int i = (int) t;
        const double prog = t - i;
        const double x = std::min (1.0, std::max (0.0, (prog - (1.0 - blend)) / blend));
        const double fr = 0.5 - 0.5 * std::cos (x * kTwoPi * 0.5);
        const int k1 = sliceAt (i), k2 = sliceAt (i + 1);
        for (int c = 0; c < 2; ++c)
        {
            const auto& t1 = tables[(size_t) k1][(size_t) c];
            const auto& t2 = tables[(size_t) k2][(size_t) c];
            auto& dst = (c == 0 ? r.left : r.right);
            const size_t o = (size_t) rep * (size_t) P;
            for (int n = 0; n < P; ++n)
                dst[o + (size_t) n] = (float) (t1[(size_t) n] * (1.0 - fr) + t2[(size_t) n] * fr);
        }
    }
    applyWidth (r.left, r.right, s.scanWidth);
    r.rootHz = sourceRate / P;
    r.loopable = true;
    r.originalKey = scan.rootMidi;
    r.mode = Mode::Scan;
    return true;
}

} // namespace autosum
