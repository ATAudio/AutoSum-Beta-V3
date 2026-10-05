// Standalone test for the DSP core.
// Build from the project folder:
//   g++ -std=c++17 -O2 -ISource Tests/EngineTest.cpp Source/SumEngine.cpp -o enginetest && ./enginetest
#include "SumEngine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

namespace
{
constexpr double sr = 44100.0;
constexpr double kTwoPi = 6.283185307179586;
int failures = 0;

void check (bool ok, const char* what, const char* detail = "")
{
    std::printf ("%-52s %s %s\n", what, ok ? "ok" : "FAIL", detail);
    failures += ok ? 0 : 1;
}

// Gaussian noise from mt19937's raw output, which is the same on every platform
// (std::normal_distribution is not: Mac and Linux give different values).
float gauss (std::mt19937& g)
{
    const double u1 = (g() + 1.0) / 4294967297.0, u2 = (g() + 1.0) / 4294967297.0;
    return (float) (std::sqrt (-2.0 * std::log (u1)) * std::cos (kTwoPi * u2));
}

double hz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

// Sine chord, optionally different notes in the second half.
std::vector<float> chord (std::vector<int> a, std::vector<int> b, double secs, float amp = 0.1f)
{
    const size_t n = (size_t) (sr * secs);
    std::vector<float> x (n, 0.0f);
    for (size_t i = 0; i < n; ++i)
        for (int m : (i < n / 2 || b.empty() ? a : b))
            x[i] += amp * (float) std::sin (kTwoPi * hz (m) * (double) i / sr);
    return x;
}

// Loud noise bursts at a steady tempo: stands in for drums.
std::vector<float> drums (double bpm, double secs, float amp, unsigned seed)
{
    const size_t n = (size_t) (sr * secs), beat = (size_t) (sr * 60.0 / bpm);
    std::mt19937 g (seed);
    std::vector<float> x (n, 0.0f);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) (i % beat) / sr;
        x[i] = amp * gauss (g) * (float) std::exp (-t * 30.0);
    }
    return x;
}

std::vector<float> mix (const std::vector<float>& a, const std::vector<float>& b)
{
    std::vector<float> x (std::min (a.size(), b.size()));
    for (size_t i = 0; i < x.size(); ++i) x[i] = a[i] + b[i];
    return x;
}

// Energy within +-3 Hz of f over a stretch of the signal.
double band (const std::vector<float>& x, size_t start, size_t len, double f)
{
    double total = 0.0;
    for (double df = -3.0; df <= 3.0; df += 1.0)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < len && start + i < x.size(); ++i)
        {
            const double ph = kTwoPi * (f + df) * (double) i / sr;
            re += x[start + i] * std::cos (ph);
            im += x[start + i] * std::sin (ph);
        }
        total += std::hypot (re, im);
    }
    return total;
}

std::vector<double> chromaOf (const std::vector<float>& x, size_t start, size_t len)
{
    std::vector<double> c (12, 0.0);
    for (int m = 45; m <= 80; ++m) c[(size_t) (m % 12)] += band (x, start, len, hz (m));
    return c;
}

double cosine (const std::vector<double>& a, const std::vector<double>& b)
{
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    return ab / std::sqrt (aa * bb + 1e-30);
}

bool finiteAndNonSilent (const autosum::Rendered& r)
{
    double e = 0;
    for (float v : r.left) { if (! std::isfinite (v)) return false; e += v * v; }
    return e > 0 && ! r.left.empty() && r.left.size() == r.right.size();
}

autosum::Rendered render (autosum::Engine& e, const autosum::Settings& s)
{
    autosum::Rendered r;
    e.render (s, r, [] { return false; });
    return r;
}
} // namespace

int main()
{
    char buf[160];

    // 1. Every mode renders on a long song.
    {
        autosum::Engine eng;
        auto x = mix (chord ({ 57, 60, 64 }, {}, 180.0), drums (120, 180.0, 0.3f, 1));
        eng.setSource ({ x, x }, sr);
        for (int m = 0; m < 3; ++m)
        {
            autosum::Settings s; s.mode = (autosum::Mode) m;
            auto t0 = std::chrono::steady_clock::now();
            auto r = render (eng, s);
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - t0).count();
            std::snprintf (buf, sizeof buf, "(%zu samples, %lld ms)", r.left.size(), (long long) ms);
            check (finiteAndNonSilent (r), m == 0 ? "Essence renders" : m == 1 ? "Time-lapse renders" : "Scan renders", buf);
        }
        autosum::Settings s; s.motion = 1.0f;
        auto t0 = std::chrono::steady_clock::now();
        auto r = render (eng, s);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - t0).count();
        std::snprintf (buf, sizeof buf, "(%.1f s note, %lld ms)", r.left.size() / sr, (long long) ms);
        check (finiteAndNonSilent (r) && r.left.size() % 131072 == 0, "Essence with Motion renders, loop length whole", buf);
    }

    // 2. Lock to C plays C at the key it's played on (no octave drop).
    {
        std::mt19937 g (1);
        std::vector<float> x ((size_t) (sr * 30)); for (auto& v : x) v = 0.1f * gauss (g);
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s; s.lockTo = autosum::LockTo::C; s.lock = 1.0f; s.focus = 0.0f;
        auto r = render (eng, s);
        const double low = band (r.left, 0, r.left.size(), hz (48)), root = band (r.left, 0, r.left.size(), hz (60));
        std::snprintf (buf, sizeof buf, "(C2 %.0f vs C3 %.0f)", low, root);
        check (root > 20.0 * low, "Lock to C: no energy an octave below", buf);
    }

    // 3. Chord keeps the strongest notes and drops a quiet extra one.
    {
        auto x = mix (chord ({ 57, 60, 64 }, {}, 20.0, 0.1f), chord ({ 66 }, {}, 20.0, 0.07f));
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s; s.lock = 1.0f;
        auto song = render (eng, s);
        s.lockTo = autosum::LockTo::Chord;
        auto ch = render (eng, s);
        const double fsSong = band (song.left, 0, song.left.size(), hz (66)) / band (song.left, 0, song.left.size(), hz (57));
        const double fsChord = band (ch.left, 0, ch.left.size(), hz (66)) / band (ch.left, 0, ch.left.size(), hz (57));
        std::snprintf (buf, sizeof buf, "(extra note vs root: song %.3f, chord %.3f)", fsSong, fsChord);
        check (fsChord < 0.3 * fsSong, "Lock to Chord drops the quiet extra note", buf);
    }

    // 4. Width.
    {
        auto l = chord ({ 57, 60, 64 }, {}, 20.0), rr = chord ({ 57, 62, 65 }, {}, 20.0);
        autosum::Engine eng; eng.setSource ({ l, rr }, sr);
        autosum::Settings s; s.width = 0.0f;
        auto mono = render (eng, s);
        bool same = true; for (size_t i = 0; i < mono.left.size(); ++i) same = same && mono.left[i] == mono.right[i];
        check (same, "Width 0% gives mono");
        s.width = 1.0f;
        auto wide = render (eng, s);
        double diff = 0; for (size_t i = 0; i < wide.left.size(); ++i) diff += std::abs (wide.left[i] - wide.right[i]);
        check (diff > 0.0, "Width 100% keeps the song's stereo");
    }

    // 5. Focus: two songs with the same drums and different chords sound more different with Focus up.
    {
        auto dr = drums (120, 60.0, 0.5f, 7);
        auto a = mix (dr, chord ({ 57, 60, 64 }, {}, 60.0, 0.03f));
        auto b = mix (dr, chord ({ 54, 58, 61 }, {}, 60.0, 0.03f));
        autosum::Engine ea, eb; ea.setSource ({ a, a }, sr); eb.setSource ({ b, b }, sr);
        double sim[2];
        for (int i = 0; i < 2; ++i)
        {
            autosum::Settings s; s.lock = 0.0f; s.focus = i == 0 ? 0.0f : 1.0f;
            auto ra = render (ea, s), rb = render (eb, s);
            sim[i] = cosine (chromaOf (ra.left, 0, 44100), chromaOf (rb.left, 0, 44100));
        }
        std::snprintf (buf, sizeof buf, "(similarity: focus 0 %.2f, focus 100 %.2f)", sim[0], sim[1]);
        check (sim[1] < sim[0] - 0.1, "Focus makes different songs sound different", buf);
    }

    // 6. Motion follows the song's chord change; without Motion it doesn't move.
    {
        auto x = chord ({ 57, 60, 64 }, { 54, 58, 61 }, 40.0);   // A minor, then F# major
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s; s.motion = 1.0f; s.motionSec = 12.0f;
        auto r = render (eng, s);
        const size_t T = r.left.size(), win = 22050;
        auto early = chromaOf (r.left, T * 1 / 8, win), late = chromaOf (r.left, T * 5 / 8, win);
        const bool followed = early[9] > early[6] && late[6] > late[9];   // A strong early, F# strong late
        std::snprintf (buf, sizeof buf, "(early A %.0f F# %.0f, late A %.0f F# %.0f)", early[9], early[6], late[9], late[6]);
        check (followed, "Motion follows the chord change", buf);
    }

    // 7. Tempo found for a steady beat; none for plain noise.
    {
        auto x = mix (drums (125, 30.0, 0.5f, 3), chord ({ 57, 60, 64 }, {}, 30.0, 0.03f));
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        auto r = render (eng, {});
        std::snprintf (buf, sizeof buf, "(found %.1f BPM, bar %.3f s)", r.bpm, r.barSeconds);
        check (std::abs (r.bpm - 125.0) < 2.5 && r.groove.size() == (size_t) autosum::kGrooveSteps && r.groove[0] == 1.0f,
               "Pulse finds the tempo and the groove", buf);

        std::mt19937 g (5);
        std::vector<float> n ((size_t) (sr * 30)); for (auto& v : n) v = 0.1f * gauss (g);
        autosum::Engine en; en.setSource ({ n, n }, sr);
        auto rn = render (en, {});
        std::snprintf (buf, sizeof buf, "(%.1f BPM)", rn.bpm);
        check (rn.bpm == 0.0 && ! rn.groove.empty(), "No tempo for steady noise; gentle swell instead", buf);
    }

    // 8. Scan builds on the section's own key.
    {
        auto x = mix (chord ({ 57, 61, 64 }, {}, 20.0), chord ({ 45 }, {}, 20.0, 0.15f));  // A major over an A bass
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s; s.mode = autosum::Mode::Scan;
        auto r = render (eng, s);
        std::snprintf (buf, sizeof buf, "(original pitch on MIDI %d, root %.1f Hz)", r.originalKey, r.rootHz);
        check (r.originalKey % 12 == 9 && std::abs (r.rootHz - hz (r.originalKey)) < 1.0, "Scan tunes to the song's key (A)", buf);
    }

    // 9. Time-lapse can play a section 1:1.
    {
        auto x = chord ({ 57, 60, 64 }, {}, 60.0);
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s; s.mode = autosum::Mode::TimeLapse; s.lengthSec = 30.0f;
        s.selStart = 0.5f; s.selEnd = 0.5f + 4.0f / 60.0f;   // a 4-second section
        auto r = render (eng, s);
        std::snprintf (buf, sizeof buf, "(%.2f s)", r.left.size() / sr);
        check (std::abs (r.left.size() / sr - 4.0) < 0.01, "Time-lapse at 1:1 lasts as long as the section", buf);
    }

    // 10. A section really changes the sound (the song changes chord halfway).
    {
        auto x = chord ({ 57, 60, 64 }, { 54, 58, 61 }, 60.0);
        autosum::Engine eng; eng.setSource ({ x, x }, sr);
        autosum::Settings s1, s2;
        s1.selStart = 0.05f; s1.selEnd = 0.45f;
        s2.selStart = 0.55f; s2.selEnd = 0.95f;
        auto r1 = render (eng, s1), r2 = render (eng, s2);
        const double sim = cosine (chromaOf (r1.left, 0, 44100), chromaOf (r2.left, 0, 44100));
        std::snprintf (buf, sizeof buf, "(similarity %.2f)", sim);
        check (sim < 0.5, "Sections from each half sound different", buf);
        check (s1 != s2, "Settings compare");
    }

    // 11. Abort is honoured.
    {
        auto x = chord ({ 57, 60, 64 }, {}, 60.0);
        autosum::Engine e2; e2.setSource ({ x, x }, sr);
        autosum::Rendered r; autosum::Settings s; s.mode = autosum::Mode::Scan;
        check (! e2.render (s, r, [] { return true; }), "Abort honoured");
    }

    // 12. Time-lapse and Scan: direction, density, scatter, width, build on, glide.
    {
        auto x = chord ({ 57, 60, 64 }, { 54, 58, 61 }, 40.0);   // A minor, then F# major
        auto xr = chord ({ 57, 60, 64 }, { 54, 58, 62 }, 40.0);  // a slightly different right channel
        autosum::Engine eng; eng.setSource ({ x, xr }, sr);
        auto chromaAt = [&] (const autosum::Rendered& r, double where)
        { const size_t n = r.left.size(), w = std::min<size_t> (n / 6, 22050); return chromaOf (r.left, (size_t) (where * (n - w)), w); };
        auto aMinorFirst = [] (const std::vector<double>& c) { return c[9] > c[6]; };   // A louder than F#

        autosum::Settings t; t.mode = autosum::Mode::TimeLapse; t.lengthSec = 4.0f; t.grainMs = 120.0f;
        auto fwd = render (eng, t);
        t.tlDirection = autosum::Direction::Backward;
        auto bwd = render (eng, t);
        t.tlDirection = autosum::Direction::PingPong;
        auto png = render (eng, t);
        check (aMinorFirst (chromaAt (fwd, 0.05)) && ! aMinorFirst (chromaAt (fwd, 0.95)), "Time-lapse forward: A minor, then F# major");
        check (! aMinorFirst (chromaAt (bwd, 0.05)) && aMinorFirst (chromaAt (bwd, 0.95)), "Time-lapse backward: F# major, then A minor");
        check (aMinorFirst (chromaAt (png, 0.05)) && ! aMinorFirst (chromaAt (png, 0.5)) && aMinorFirst (chromaAt (png, 0.95)),
               "Time-lapse ping-pong ends where it starts");

        t.tlDirection = autosum::Direction::Forward;
        t.density = 1.0f;
        auto dense = render (eng, t);
        t.density = 0.38f; t.scatter = 1.0f;
        auto scat = render (eng, t);
        double dd = 0, ds = 0;
        for (size_t i = 0; i < fwd.left.size(); ++i) { dd += std::abs (dense.left[i] - fwd.left[i]); ds += std::abs (scat.left[i] - fwd.left[i]); }
        check (dd > 0 && ds > 0 && finiteAndNonSilent (dense) && finiteAndNonSilent (scat), "Density and Scatter change the sound");

        t.scatter = 0.0f; t.tlWidth = 0.0f;
        auto tmono = render (eng, t);
        bool same = true; for (size_t i = 0; i < tmono.left.size(); ++i) same = same && tmono.left[i] == tmono.right[i];
        check (same && tmono.pulseAllowed, "Time-lapse Width 0% is mono; Pulse available");

        autosum::Settings c; c.mode = autosum::Mode::Scan;
        c.buildOn = 0;
        auto onC = render (eng, c);
        std::snprintf (buf, sizeof buf, "(MIDI %d)", onC.originalKey);
        check (onC.originalKey % 12 == 0, "Scan Build on C puts the original pitch on C", buf);

        // A tone on A that brightens steadily from start to end.
        const size_t nb = (size_t) (sr * 30.0);
        std::vector<float> bright (nb);
        for (size_t i = 0; i < nb; ++i)
        {
            const double tau = (double) i / nb, t = (double) i / sr;
            double v = 0.3 * std::sin (kTwoPi * 110.0 * t);
            for (int h = 4; h <= 8; ++h) v += 0.3 * tau * std::sin (kTwoPi * 110.0 * h * t);
            bright[i] = (float) v;
        }
        autosum::Engine eb; eb.setSource ({ bright, bright }, sr);
        auto brightness = [&] (const autosum::Rendered& r, double where)
        {
            const size_t n = r.left.size(), w = 8820, at = (size_t) (where * (n - w));
            return band (r.left, at, w, 660.0) / band (r.left, at, w, 110.0);
        };
        autosum::Settings c2; c2.mode = autosum::Mode::Scan; c2.scanSec = 8.0f;
        auto sf = render (eb, c2);
        c2.scanDirection = autosum::Direction::Backward;
        auto sb = render (eb, c2);
        std::snprintf (buf, sizeof buf, "(forward %.2f -> %.2f, backward %.2f -> %.2f)",
                       brightness (sf, 0.05), brightness (sf, 0.9), brightness (sb, 0.05), brightness (sb, 0.9));
        check (brightness (sf, 0.05) < brightness (sf, 0.9) && brightness (sb, 0.05) > brightness (sb, 0.9),
               "Scan direction: forward brightens, backward darkens", buf);

        c2.scanDirection = autosum::Direction::Forward; c2.glide = 0.0f;
        auto stepped = render (eb, c2);
        // Share of cycles identical to the one before: stepped holds still most of the time, smooth never does.
        auto still = [] (const autosum::Rendered& r, int P)
        {
            int same = 0, total = 0;
            for (size_t o = (size_t) P; o + (size_t) P <= r.left.size(); o += (size_t) P, ++total)
            {
                double d = 0;
                for (int n = 0; n < P; ++n) d += std::abs (r.left[o + (size_t) n] - r.left[o + (size_t) n - (size_t) P]);
                same += d < 1e-4 ? 1 : 0;
            }
            return (double) same / std::max (1, total);
        };
        const int P = (int) std::lround (sr / sf.rootHz);
        std::snprintf (buf, sizeof buf, "(cycles holding still: smooth %.0f%%, stepped %.0f%%)", 100 * still (sf, P), 100 * still (stepped, P));
        check (still (stepped, P) > 0.5 && still (sf, P) < 0.05, "Scan Glide 0% steps instead of blending", buf);

        c = autosum::Settings(); c.mode = autosum::Mode::Scan;
        c.glide = 1.0f; c.scanWidth = 0.0f;
        auto smono = render (eng, c);
        same = true; for (size_t i = 0; i < smono.left.size(); ++i) same = same && smono.left[i] == smono.right[i];
        check (same, "Scan Width 0% is mono");
    }

    std::printf (failures ? "FAILURES: %d\n" : "ALL PASSED\n", failures);
    return failures;
}
