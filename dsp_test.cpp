// Pruebas del motor de audio de "Rescate de Voz" (sin JUCE).
// Compilar:  g++ -O2 -std=c++17 -I ../Source dsp_test.cpp -o dsp_test && ./dsp_test

#include "VoiceRescueDSP.h"

#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace rescate;

static int failures = 0;
#define CHECK(cond, msg)                                                        \
    do { if (! (cond)) { std::printf ("  [FALLO] %s\n", msg); ++failures; }      \
         else          { std::printf ("  [ok]    %s\n", msg); } } while (0)

// ---------------------------------------------------------------- FFT / medidas
static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

struct Spectrum
{
    std::vector<double> power; // |X|^2 por bin
    double fs = 44100.0;
    size_t n = 0;

    Spectrum (const std::vector<float>& x, double sampleRate, size_t skip = 0)
    {
        fs = sampleRate;
        n = 1;
        while (n * 2 <= x.size() - skip) n *= 2;
        std::vector<std::complex<double>> a (n);
        for (size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) n);
            a[i] = (double) x[skip + i] * w;
        }
        fft (a);
        power.resize (n / 2);
        for (size_t i = 0; i < n / 2; ++i) power[i] = std::norm (a[i]);
    }

    double band (double f1, double f2) const
    {
        const double hz = fs / (double) n;
        double e = 0.0;
        for (size_t i = (size_t) std::max (1.0, f1 / hz); i < power.size() && (double) i * hz < f2; ++i)
            e += power[i];
        return e;
    }

    double bandDb (double f1, double f2) const { return 10.0 * std::log10 (band (f1, f2) + 1e-30); }
};

static double peakOf (const std::vector<float>& x, size_t skip = 0)
{
    double p = 0; for (size_t i = skip; i < x.size(); ++i) p = std::max (p, (double) std::abs (x[i])); return p;
}
static double rmsOf (const std::vector<float>& x, size_t skip = 0)
{
    double s = 0; for (size_t i = skip; i < x.size(); ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) (x.size() - skip));
}

// ---------------------------------------------------------------- senales de prueba
static std::vector<float> makeVoice (double f0, double fs, size_t n, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> ph (0.0, 2.0 * kPi);

    const double F[3] = { 650.0, 1700.0, 2900.0 }, BW[3] = { 120.0, 150.0, 200.0 }, A[3] = { 1.0, 0.6, 0.3 };
    const int numH = (int) (11000.0 / f0);
    std::vector<double> amp (numH + 1), phase (numH + 1);
    for (int h = 1; h <= numH; ++h)
    {
        const double f = f0 * h;
        double g = 0.0;
        for (int k = 0; k < 3; ++k) g += A[k] / std::sqrt (1.0 + std::pow ((f - F[k]) / BW[k], 2.0));
        amp[h] = g / std::pow ((double) h, 1.3) + 0.002;
        phase[h] = ph (rng);
    }

    std::vector<float> y (n);
    double fphase = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / fs;
        const double vib = 1.0 + 0.006 * std::sin (2.0 * kPi * 5.0 * t);
        fphase += 2.0 * kPi * f0 * vib / fs;
        double s = 0.0;
        for (int h = 1; h <= numH; ++h) s += amp[h] * std::sin (h * fphase + phase[h]);
        y[i] = (float) (s * (0.85 + 0.15 * std::sin (2.0 * kPi * 3.0 * t)));
    }
    const double pk = peakOf (y);
    for (auto& v : y) v = (float) (v / pk * 0.6);
    return y;
}

static std::vector<float> distort (const std::vector<float>& x, int type)
{
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double v = x[i];
        double d;
        if (type == 0)      d = std::tanh (5.0 * v);                                   // saturacion suave fuerte
        else if (type == 1) d = std::tanh (3.0 * v + 0.4) - std::tanh (0.4);           // asimetrica (armonicos pares)
        else                d = std::max (-0.5, std::min (0.5, 3.0 * v)) * 2.0;        // recorte duro
        y[i] = (float) d;
    }
    const double pk = peakOf (y);
    for (auto& v : y) v = (float) (v / pk * 0.6);
    return y;
}

static std::vector<float> runEngine (Engine& e, const std::vector<float>& in, int numCh = 1)
{
    std::vector<float> out = in;
    std::mt19937 rng (7);
    size_t pos = 0;
    while (pos < out.size())
    {
        const size_t len = std::min<size_t> (out.size() - pos, 1 + (rng() % 700));
        float* ptr[2] = { out.data() + pos, out.data() + pos };
        e.process (ptr, numCh, (int) len);
        pos += len;
    }
    return out;
}

static std::vector<float> sine (double f, double fs, size_t n, double amp)
{
    std::vector<float> y (n);
    for (size_t i = 0; i < n; ++i) y[i] = (float) (amp * std::sin (2.0 * kPi * f * (double) i / fs));
    return y;
}

// "Aspereza": energia 2.5-6 kHz respecto a 0.8-2.5 kHz
static double harshness (const std::vector<float>& x, double fs, size_t skip)
{
    Spectrum s (x, fs, skip);
    return s.bandDb (2500, 6000) - s.bandDb (800, 2500);
}

// Distancia de balance tonal (octavas 125 Hz - 16 kHz), con el nivel normalizado
static double tonalDistance (const std::vector<float>& a, const std::vector<float>& b, double fs, size_t skip)
{
    const double edges[] = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    Spectrum sa (a, fs, skip), sb (b, fs, skip);
    double da[7], db[7], ma = 0, mb = 0;
    for (int i = 0; i < 7; ++i)
    {
        da[i] = sa.bandDb (edges[i], edges[i + 1]); ma += da[i] / 7;
        db[i] = sb.bandDb (edges[i], edges[i + 1]); mb += db[i] / 7;
    }
    double s = 0;
    for (int i = 0; i < 7; ++i) s += std::pow ((da[i] - ma) - (db[i] - mb), 2.0) / 7;
    return std::sqrt (s);
}

// ---------------------------------------------------------------- pruebas
int main()
{
    const double fs = 44100.0;
    const size_t N = 1 << 17;       // ~3 s
    const size_t skip = 8192;
    Engine e;

    std::printf ("== 1. Todo en cero: debe ser transparente y con latencia fija (%d muestras)\n", Engine::kLatency);
    {
        e.prepare (fs, 1);
        Params p; // todo por defecto
        e.setParams (p);
        double worstDev = 0.0;
        for (double f : { 100.0, 250.0, 1000.0, 4000.0, 8000.0, 14000.0 })
        {
            auto in  = sine (f, fs, 1 << 15, 0.3);
            e.prepare (fs, 1); e.setParams (p);
            auto out = runEngine (e, in);
            const double gDb = 20.0 * std::log10 (rmsOf (out, skip) / rmsOf (in, skip));
            worstDev = std::max (worstDev, std::abs (gDb));
            std::printf ("     %6.0f Hz: ganancia %+.3f dB\n", f, gDb);
        }
        CHECK (worstDev < 0.35, "respuesta plana (+-0.35 dB) de 100 Hz a 14 kHz");

        // Latencia: correlacion cruzada con la entrada
        auto in = makeVoice (160.0, fs, 1 << 15);
        e.prepare (fs, 1); e.setParams (p);
        auto out = runEngine (e, in);
        int bestLag = 0; double best = -1;
        for (int lag = 0; lag < 80; ++lag)
        {
            double c = 0; for (size_t i = 4096; i < 20000; ++i) c += (double) out[i] * in[i - lag];
            if (c > best) { best = c; bestLag = lag; }
        }
        std::printf ("     latencia medida: %d muestras\n", bestLag);
        CHECK (bestLag == Engine::kLatency, "la latencia medida coincide con la que se informa al host");
    }

    std::printf ("== 2. Bypass: copia exacta retrasada\n");
    {
        e.prepare (fs, 1);
        Params p; p.bypass = true; p.repair = 1; p.saturation = 1; p.clean = 1; p.body = 1;
        e.setParams (p);
        auto in = makeVoice (200.0, fs, 1 << 15);
        auto out = runEngine (e, in);
        double maxErr = 0;
        for (size_t i = 4096; i < in.size(); ++i) maxErr = std::max (maxErr, (double) std::abs (out[i] - in[i - Engine::kLatency]));
        CHECK (maxErr < 1e-6, "bypass = entrada retrasada, sin cambios");
    }

    std::printf ("== 3. Estabilidad: valores extremos, silencio, distintas frecuencias de muestreo\n");
    {
        bool ok = true;
        for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Engine ee; ee.prepare (sr, 2);
            std::mt19937 rng (3);
            std::uniform_real_distribution<float> u (-1.0f, 1.0f);
            std::vector<float> l (1 << 15), r (1 << 15);
            for (size_t i = 0; i < l.size(); ++i) { l[i] = 10.0f * u (rng); r[i] = (i % 1000 < 3) ? 40.0f : u (rng); }
            for (int k = 0; k < 6; ++k)
            {
                Params p; p.inputDb = (k % 2) ? 24.f : -24.f; p.outputDb = 24.f; p.repair = u (rng) * .5f + .5f;
                p.clean = 1; p.clarity = 1; p.body = 1; p.saturation = (k < 3) ? 1.f : 0.3f; p.mode = k % 3; p.deEss = true;
                ee.setParams (p);
                float* ptr[2] = { l.data(), r.data() };
                std::vector<float> l2 = l, r2 = r; ptr[0] = l2.data(); ptr[1] = r2.data();
                ee.process (ptr, 2, (int) l2.size());
                for (size_t i = 0; i < l2.size(); ++i)
                    if (! std::isfinite (l2[i]) || ! std::isfinite (r2[i]) || std::abs (l2[i]) > 1e5f) ok = false;
            }
            // silencio despues de ruido fuerte: debe quedar en silencio
            std::vector<float> z ((size_t) sr, 0.0f);
            float* pz[2] = { z.data(), z.data() };
            Params p; p.repair = 1; p.saturation = 1; ee.setParams (p);
            ee.process (pz, 1, (int) z.size());
            for (size_t i = z.size() - 256; i < z.size(); ++i) if (std::abs (z[i]) > 1e-4f) ok = false;
        }
        CHECK (ok, "sin NaN/Inf ni explosiones (22 kHz a 192 kHz, estereo, extremos)");
    }

    std::printf ("== 4a. Reparar: deshace una saturacion suave (tono de 400 Hz pasado por tanh)\n");
    {
        auto tone = sine (400.0, fs, 1 << 16, 0.4);
        std::vector<float> sat (tone.size());
        for (size_t i = 0; i < tone.size(); ++i) sat[i] = (float) std::tanh (2.2 * tone[i]);

        auto thd = [&] (const std::vector<float>& x)
        {
            Spectrum s (x, fs, skip);
            const double f1 = s.band (360, 440);
            double h = 0; for (int k = 2; k <= 9; ++k) h += s.band (400.0 * k * 0.96, 400.0 * k * 1.04);
            return 10.0 * std::log10 (h / f1);
        };

        const double before = thd (sat);
        std::printf ("     sin reparar: distorsion armonica %+.1f dB\n", before);
        double best = before;
        for (float amt : { 0.25f, 0.5f, 0.75f, 1.0f })
        {
            Params p; p.repair = amt; e.prepare (fs, 1); e.setParams (p);
            const double d = thd (runEngine (e, sat));
            best = std::min (best, d);
            std::printf ("     Reparar %.2f: distorsion armonica %+.1f dB\n", amt, d);
        }
        CHECK (best < before - 10.0, "Reparar reduce la distorsion armonica en mas de 10 dB");
    }

    std::printf ("== 4b. Reparar sobre una voz saturada suavemente (SDR frente a la voz limpia, en dB; mas alto = mejor)\n");
    {
        double bestGain = -99;
        for (double f0 : { 110.0, 160.0, 220.0 })
        {
            auto clean = makeVoice (f0, fs, N, (unsigned) f0);
            std::vector<float> dist (clean.size());
            for (size_t i = 0; i < clean.size(); ++i) dist[i] = (float) (0.5 * std::tanh (2.5 * clean[i]));

            auto sdr = [&] (const std::vector<float>& y, int lag)
            {
                double xy = 0, yy = 0, xx = 0;
                for (size_t i = skip; i + (size_t) lag < y.size(); ++i)
                { const double c = clean[i], o = y[i + lag]; xy += c * o; yy += o * o; xx += c * c; }
                const double g = xy / yy;
                double err = 0;
                for (size_t i = skip; i + (size_t) lag < y.size(); ++i)
                { const double d = clean[i] - g * y[i + lag]; err += d * d; }
                return 10.0 * std::log10 (xx / err);
            };

            const double s0 = sdr (dist, 0);
            std::printf ("     f0=%3.0f Hz  voz saturada: %5.1f dB |", f0, s0);
            for (float amt : { 0.4f, 0.7f, 1.0f })
            {
                Params p; p.repair = amt; e.prepare (fs, 1); e.setParams (p);
                const double s1 = sdr (runEngine (e, dist), Engine::kLatency);
                bestGain = std::max (bestGain, s1 - s0);
                std::printf ("  Reparar %.1f: %5.1f dB", amt, s1);
            }
            Params p; p.repair = 0.8f; p.mode = 2; e.prepare (fs, 1); e.setParams (p);
            std::printf ("  | modo Fuerte 0.8: %5.1f dB\n", sdr (runEngine (e, dist), Engine::kLatency));
        }
        CHECK (bestGain > 2.0, "Reparar acerca la forma de onda a la voz limpia (mejora de SDR > 2 dB)");
    }

    std::printf ("== 4c. Limpiar sobre voz saturada (aspereza = dB entre 2.5-6 kHz y 0.8-2.5 kHz)\n");
    std::printf ("     (distancia = diferencia de balance tonal frente a la voz limpia, en dB, por octavas)\n");
    {
        const char* names[] = { "saturacion suave fuerte", "saturacion asimetrica", "recorte duro" };
        int harsher = 0, closer = 0, farther = 0;
        for (double f0 : { 110.0, 160.0, 220.0 })
        {
            auto clean = makeVoice (f0, fs, N, (unsigned) f0);
            for (int type = 0; type < 3; ++type)
            {
                auto dist = distort (clean, type);
                const double hC = harshness (clean, fs, skip), hD = harshness (dist, fs, skip);
                const double dD = tonalDistance (clean, dist, fs, skip);
                std::printf ("     f0=%3.0f Hz %-24s aspereza: limpia %+5.1f | saturada %+5.1f |", f0, names[type], hC, hD);
                double h35 = 0, d35 = 0;
                for (float amt : { 0.35f, 0.7f })
                {
                    Params p; p.clean = amt; e.prepare (fs, 1); e.setParams (p);
                    auto fixed = runEngine (e, dist);
                    const double hF = harshness (fixed, fs, skip), dF = tonalDistance (clean, fixed, fs, skip);
                    std::printf (" Limpiar %.2f: %+5.1f (dist. %3.1f)", amt, hF, dF);
                    if (amt < 0.5f) { h35 = hF; d35 = dF; }
                }
                std::printf ("  [saturada: dist. %3.1f]\n", dD);
                if (hD > hC + 1.5)  // casos en los que la saturacion SI hizo la voz mas aspera
                {
                    ++harsher;
                    if (std::abs (h35 - hC) < std::abs (hD - hC)) ++closer;
                    if (d35 > dD + 1.0) ++farther;
                }
            }
        }
        std::printf ("     con Limpiar 0.35 la aspereza queda mas cerca de la voz limpia en %d de %d casos donde la saturacion la hizo mas aspera\n", closer, harsher);
        CHECK (harsher > 0 && closer == harsher && farther == 0, "Limpiar (0.35) acerca la aspereza a la de la voz limpia sin alterar el balance tonal general (>1 dB)");
    }

    std::printf ("== 4d. Claridad\n");
    {
        auto v = makeVoice (160.0, fs, N, 11);
        Params p0; e.prepare (fs, 1); e.setParams (p0);
        Spectrum a (runEngine (e, v), fs, skip);
        Params p1; p1.clarity = 1.0f; e.prepare (fs, 1); e.setParams (p1);
        Spectrum b (runEngine (e, v), fs, skip);
        const double mud = b.bandDb (200, 450) - a.bandDb (200, 450);
        const double pres = b.bandDb (1800, 2800) - a.bandDb (1800, 2800);
        const double air = b.bandDb (9000, 16000) - a.bandDb (9000, 16000);
        std::printf ("     Claridad al maximo: 200-450 Hz %+.1f dB, 1.8-2.8 kHz %+.1f dB, 9-16 kHz %+.1f dB\n", mud, pres, air);
        CHECK (mud < -1.5 && pres > 1.0 && air > 2.0, "Claridad quita turbiedad y suma presencia y aire");
    }

    std::printf ("== 5. Perillas Cuerpo y Saturacion\n");
    {
        auto v = makeVoice (140.0, fs, N, 5);
        Params p0; e.prepare (fs, 1); e.setParams (p0);
        auto base = runEngine (e, v);
        Spectrum sb (base, fs, skip);

        Params pb; pb.body = 1.0f; e.prepare (fs, 1); e.setParams (pb);
        auto withBody = runEngine (e, v);
        Spectrum sw (withBody, fs, skip);
        const double lowGain = sw.bandDb (80, 300) - sb.bandDb (80, 300);
        const double highGain = sw.bandDb (4000, 8000) - sb.bandDb (4000, 8000);
        std::printf ("     Cuerpo al maximo: graves (80-300 Hz) %+.1f dB, agudos (4-8 kHz) %+.1f dB\n", lowGain, highGain);
        CHECK (lowGain > 3.5 && std::abs (highGain) < 1.0, "Cuerpo sube los graves y deja los agudos intactos");

        // Saturacion: armonicos de un tono de 1 kHz
        auto tone = sine (1000.0, fs, 1 << 16, 0.25);
        for (float amt : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            Params ps; ps.saturation = amt; e.prepare (fs, 1); e.setParams (ps);
            auto o = runEngine (e, tone);
            Spectrum s (o, fs, skip);
            const double fund = s.bandDb (900, 1100);
            const double h2 = s.bandDb (1900, 2100) - fund, h3 = s.bandDb (2900, 3100) - fund, h5 = s.bandDb (4900, 5100) - fund;
            std::printf ("     Saturacion %.2f: 2a %+6.1f dB, 3a %+6.1f dB, 5a %+6.1f dB, nivel %+.1f dB\n",
                         amt, h2, h3, h5, 20.0 * std::log10 (rmsOf (o, skip) / rmsOf (tone, skip)));
        }
        Params ps; ps.saturation = 1.0f; e.prepare (fs, 1); e.setParams (ps);
        auto o = runEngine (e, tone);
        Spectrum s (o, fs, skip);
        CHECK (s.bandDb (2900, 3100) - s.bandDb (900, 1100) > -40.0, "Saturacion al maximo genera armonicos claros");

        // Aliasing: tono de 9 kHz muy saturado; su 3a armonica (27 kHz) rebota a 17.1 kHz
        auto hi = sine (9000.0, fs, 1 << 16, 0.25);
        e.prepare (fs, 1); e.setParams (ps);
        auto oh = runEngine (e, hi);
        Spectrum sh (oh, fs, skip);
        const double alias = sh.bandDb (16900, 17300) - sh.bandDb (8900, 9100);
        std::printf ("     aliasing de la 3a armonica de 9 kHz (a 17.1 kHz): %+.1f dB respecto al tono\n", alias);
        CHECK (alias < -30.0, "el sobremuestreo mantiene el aliasing por debajo de -30 dB");
    }

    std::printf ("== 6. Mezcla (dry/wet)\n");
    {
        auto v = makeVoice (180.0, fs, 1 << 15, 9);
        Params p; p.saturation = 1; p.repair = 1; p.mix = 0.0f;
        e.prepare (fs, 1); e.setParams (p);
        auto o = runEngine (e, v);
        double maxErr = 0;
        for (size_t i = 4096; i < v.size(); ++i) maxErr = std::max (maxErr, (double) std::abs (o[i] - v[i - Engine::kLatency]));
        CHECK (maxErr < 1e-6, "Mezcla = 0% devuelve la voz original (con la misma latencia)");
    }

    std::printf ("\n%s (%d fallos)\n", failures == 0 ? "TODAS LAS PRUEBAS PASARON" : "HAY PRUEBAS FALLIDAS", failures);
    return failures == 0 ? 0 : 1;
}
