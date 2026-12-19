// Rescate de Voz - motor de audio (sin dependencias de JUCE)
//
// Cadena de procesamiento (por canal, canales enlazados en las partes dinamicas):
//   Entrada -> Reparar -> Limpiar (aspereza 2.5-6 kHz + siseo opcional + filtro de fizz)
//           -> Claridad (EQ) -> Cuerpo (shelf grave + armonicos graves)
//           -> Saturacion (2x sobremuestreo) -> bloqueo DC -> Salida -> Mezcla
//
// Todo el codigo es "header-only" para poder probarlo con un programa de consola
// (tests/dsp_test.cpp) sin necesidad de compilar JUCE.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rescate
{
static constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// Parametros (valores "reales" que llegan desde el plugin)
// ---------------------------------------------------------------------------
struct Params
{
    float inputDb    = 0.0f;  // -24..+24 dB
    float repair     = 0.0f;  // 0..1  Reparar
    float clean      = 0.0f;  // 0..1  Limpiar (quita aspereza/fizz)
    float clarity    = 0.0f;  // 0..1  Claridad
    float body       = 0.0f;  // 0..1  Cuerpo
    float saturation = 0.0f;  // 0..1  Saturacion
    float outputDb   = 0.0f;  // -24..+24 dB
    float mix        = 1.0f;  // 0..1  (0 = seco, 1 = procesado)
    int   mode       = 1;     // 0 Suave, 1 Normal, 2 Fuerte
    bool  deEss      = false; // Anti-siseo
    bool  bypass     = false;
};

// ---------------------------------------------------------------------------
// Utilidades
// ---------------------------------------------------------------------------
inline double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

// ---------------------------------------------------------------------------
// Filtros biquad (formulas RBJ "Audio EQ Cookbook")
// ---------------------------------------------------------------------------
struct BiquadCoefs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

namespace biquad
{
    inline BiquadCoefs make (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        BiquadCoefs c;
        c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0;
        c.a1 = a1 / a0; c.a2 = a2 / a0;
        return c;
    }

    inline double limitFreq (double fs, double f) { return clampd (f, 5.0, 0.45 * fs); }

    inline BiquadCoefs lowpass (double fs, double f, double q)
    {
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        return make ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }

    inline BiquadCoefs highpass (double fs, double f, double q)
    {
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        return make ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }

    // Pasa-banda con ganancia 0 dB en el centro
    inline BiquadCoefs bandpass (double fs, double f, double q)
    {
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        return make (al, 0.0, -al, 1 + al, -2 * c, 1 - al);
    }

    inline BiquadCoefs peaking (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        return make (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }

    inline BiquadCoefs lowShelf (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        const double t = 2.0 * std::sqrt (A) * al;
        return make (A * ((A + 1) - (A - 1) * c + t),
                     2 * A * ((A - 1) - (A + 1) * c),
                     A * ((A + 1) - (A - 1) * c - t),
                     (A + 1) + (A - 1) * c + t,
                     -2 * ((A - 1) + (A + 1) * c),
                     (A + 1) + (A - 1) * c - t);
    }

    inline BiquadCoefs highShelf (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * limitFreq (fs, f) / fs, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        const double t = 2.0 * std::sqrt (A) * al;
        return make (A * ((A + 1) + (A - 1) * c + t),
                     -2 * A * ((A - 1) + (A + 1) * c),
                     A * ((A + 1) + (A - 1) * c - t),
                     (A + 1) - (A - 1) * c + t,
                     2 * ((A - 1) - (A + 1) * c),
                     (A + 1) - (A - 1) * c - t);
    }
}

class Biquad
{
public:
    void setCoefs (const BiquadCoefs& c) { k = c; }
    void reset() { z1 = z2 = 0.0; }

    inline double process (double x)
    {
        const double y = k.b0 * x + z1;
        z1 = k.b1 * x - k.a1 * y + z2;
        z2 = k.b2 * x - k.a2 * y;
        return y;
    }

private:
    BiquadCoefs k;
    double z1 = 0.0, z2 = 0.0;
};

// ---------------------------------------------------------------------------
// Sobremuestreo x2 con filtro FIR de media banda (fase lineal)
// Latencia total (subida + bajada) = 31 muestras a la frecuencia base.
// ---------------------------------------------------------------------------
struct HalfBandTaps
{
    static constexpr int N = 63;
    float h[N];

    static double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    HalfBandTaps()
    {
        const int M = (N - 1) / 2;
        const double beta = 7.0;
        double tmp[N];
        double sum = 0.0;

        for (int i = 0; i < N; ++i)
        {
            const double t = (double) (i - M);
            const double sinc = (t == 0.0) ? 1.0 : std::sin (kPi * 0.5 * t) / (kPi * 0.5 * t);
            const double r = t / (double) M;
            const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            tmp[i] = 0.5 * sinc * w;
            sum += tmp[i];
        }

        for (int i = 0; i < N; ++i)
            h[i] = (float) (tmp[i] / sum);
    }
};

class Oversampler2x
{
public:
    static constexpr int N = HalfBandTaps::N;
    static constexpr int kLatency = (N - 1) / 2; // en muestras a la frecuencia base

    Oversampler2x() { reset(); }

    static const HalfBandTaps& taps()
    {
        static const HalfBandTaps t;
        return t;
    }

    void reset()
    {
        std::fill (up, up + 2 * N, 0.0f);
        std::fill (dn, dn + 2 * N, 0.0f);
        upPos = dnPos = 0;
    }

    template <class F>
    float process (float x, F&& nonlinear)
    {
        const float* h = taps().h;

        float a = pushAndDot (up, upPos, 2.0f * x, h);
        a = nonlinear (a);
        push (dn, dnPos, a);
        const float y = dot (dn, dnPos, h);

        float b = pushAndDot (up, upPos, 0.0f, h);
        b = nonlinear (b);
        push (dn, dnPos, b);

        return y;
    }

private:
    static void push (float* hist, int& pos, float v)
    {
        pos = (pos == 0) ? N - 1 : pos - 1;
        hist[pos] = v;
        hist[pos + N] = v;
    }

    static float dot (const float* hist, int pos, const float* h)
    {
        float acc = 0.0f;
        const float* p = hist + pos;
        for (int i = 0; i < N; ++i)
            acc += h[i] * p[i];
        return acc;
    }

    static float pushAndDot (float* hist, int& pos, float v, const float* h)
    {
        push (hist, pos, v);
        return dot (hist, pos, h);
    }

    float up[2 * N], dn[2 * N];
    int upPos = 0, dnPos = 0;
};

// ---------------------------------------------------------------------------
// Motor principal
// ---------------------------------------------------------------------------
class Engine
{
public:
    static constexpr int kMaxChannels  = 2;
    static constexpr int kControlBlock = 32;
    static constexpr int kLatency      = Oversampler2x::kLatency;

    int getLatencySamples() const { return kLatency; }

    void prepare (double sampleRate, int numChannels)
    {
        fs   = sampleRate > 8000.0 ? sampleRate : 44100.0;
        nch  = std::max (1, std::min (numChannels, (int) kMaxChannels));
        Oversampler2x::taps(); // fuerza la creacion de la tabla fuera del hilo de audio

        smoothCoef = 1.0 - std::exp (-(double) kControlBlock / (fs * 0.020));
        envAttack  = 1.0 - std::exp (-1.0 / (fs * 0.002));
        envRelease = 1.0 - std::exp (-1.0 / (fs * 0.040));
        rhoDecay   = std::exp (-1.0 / (fs * 0.300));

        const auto bpH = biquad::bandpass (fs, 3800.0, 0.9);
        const auto bpR = biquad::bandpass (fs, 1400.0, 0.9);
        const auto bpE = biquad::bandpass (fs, 7500.0, 1.1);
        const auto bHP = biquad::highpass (fs, 60.0, 0.707);
        const auto bLP = biquad::lowpass  (fs, 250.0, 0.707);
        const auto dcc = biquad::highpass (fs, 8.0, 0.707);

        for (auto& c : chan)
        {
            c.bpH.setCoefs (bpH); c.bpR.setCoefs (bpR); c.bpE.setCoefs (bpE);
            c.bodyHP.setCoefs (bHP); c.bodyLP.setCoefs (bLP); c.dc.setCoefs (dcc);
        }

        reset();
        firstParams = true;
    }

    void reset()
    {
        for (auto& c : chan)
        {
            c.bpH.reset(); c.bpR.reset(); c.bpE.reset();
            c.harshBell.reset(); c.lp.reset(); c.mud.reset(); c.pres.reset(); c.air.reset();
            c.bodyShelf.reset(); c.bodyHP.reset(); c.bodyLP.reset(); c.dc.reset();
            c.os.reset();
            std::fill (c.dryBuf, c.dryBuf + kDryBufSize, 0.0f);
            c.dryPos = 0;
            c.envH = c.envR = c.envE = 0.0;
        }
        gHSmooth = gESmooth = 1.0;
        rho = kRhoFloor;
    }

    void setParams (const Params& p)
    {
        const double m = (p.mode == 0) ? 0.6 : (p.mode == 2 ? 1.5 : 1.0);

        inGain.t    = dbToGain (clampd (p.inputDb,  -24.0, 24.0));
        outGain.t   = dbToGain (clampd (p.outputDb, -24.0, 24.0));
        repairS.t   = clampd (p.repair, 0.0, 1.0) * m;
        cleanS.t    = clampd (p.clean,  0.0, 1.0) * m;
        clarityS.t  = clampd (p.clarity, 0.0, 1.0);
        bodyS.t     = clampd (p.body, 0.0, 1.0);
        satS.t      = clampd (p.saturation, 0.0, 1.0);
        mixS.t      = clampd (p.mix, 0.0, 1.0);
        bypassS.t   = p.bypass ? 1.0 : 0.0;
        essS.t      = p.deEss ? 1.0 : 0.0;

        if (firstParams)
        {
            for (auto* s : { &inGain, &outGain, &repairS, &cleanS, &clarityS, &bodyS, &satS, &mixS, &bypassS, &essS })
                s->v = s->t;
            firstParams = false;
        }
    }

    // Procesa en el sitio. 'io' = un puntero por canal.
    void process (float* const* io, int numChannels, int numSamples)
    {
        const int ch = std::max (1, std::min (numChannels, nch));
        needReset = false;

        int pos = 0;
        while (pos < numSamples)
        {
            const int len = std::min ((int) kControlBlock, numSamples - pos);
            updateControl();
            for (int i = 0; i < len; ++i)
                processFrame (io, ch, pos + i);
            pos += len;
        }

        if (needReset)
            reset();
    }

private:
    struct Smoothed
    {
        double v = 0.0, t = 0.0;
        void tick (double a) { v += a * (t - v); }
    };

    static constexpr int kDryBufSize = 64;
    static_assert (kLatency < kDryBufSize, "buffer de retardo seco demasiado corto");

    struct Chan
    {
        Biquad bpH, bpR, bpE, harshBell, lp, mud, pres, air, bodyShelf, bodyHP, bodyLP, dc;
        Oversampler2x os;
        float dryBuf[kDryBufSize];
        int dryPos = 0;
        double envH = 0.0, envR = 0.0, envE = 0.0;
        // temporales del frame actual
        double v = 0.0, hb = 0.0, eb = 0.0, dryOut = 0.0;
    };

    void updateControl()
    {
        const double a = smoothCoef;
        for (auto* s : { &inGain, &outGain, &repairS, &cleanS, &clarityS, &bodyS, &satS, &mixS, &bypassS, &essS })
            s->tick (a);

        // Filtro de fizz (agudos): 20 kHz -> 11 kHz segun Limpiar
        const double clean1 = std::min (1.0, cleanS.v);
        const double lpMax  = std::min (20000.0, 0.45 * fs);
        const double lpF    = std::exp (std::log (lpMax) + (std::log (11000.0) - std::log (lpMax)) * clean1);
        const auto lpC = biquad::lowpass (fs, std::min (lpF, lpMax), 0.707);

        // Corte fijo suave de la zona de aspereza (hasta -6 dB a 3.8 kHz)
        const auto harshC = biquad::peaking (fs, 3800.0, 0.8, -6.0 * clean1);

        // Claridad
        const double cl = clampd (clarityS.v, 0.0, 1.0);
        const auto mudC  = biquad::peaking   (fs, 300.0,   0.9, -4.5 * cl);
        const auto presC = biquad::peaking   (fs, 2200.0,  0.8,  2.5 * cl);
        const auto airC  = biquad::highShelf (fs, 10000.0, 0.7,  4.0 * cl);

        // Cuerpo
        const double bd = clampd (bodyS.v, 0.0, 1.0);
        const auto bodyC = biquad::lowShelf (fs, 240.0, 0.7, 6.0 * bd);

        for (auto& c : chan)
        {
            c.harshBell.setCoefs (harshC);
            c.lp.setCoefs (lpC);
            c.mud.setCoefs (mudC); c.pres.setCoefs (presC); c.air.setCoefs (airC);
            c.bodyShelf.setCoefs (bodyC);
        }

        // Saturacion
        const double s = clampd (satS.v, 0.0, 1.0);
        const double drive = 1.0 + 7.0 * s * s;
        const double bias  = 0.12 * s;
        satMixF     = (float) std::min (1.0, 2.0 * s);
        driveF      = (float) drive;
        biasF       = (float) bias;
        tanhBiasF   = (float) std::tanh (bias);
        compF       = (float) (0.25 / (std::tanh (drive * 0.25 + bias) - std::tanh (bias)));
    }

    void processFrame (float* const* io, int numCh, int idx)
    {
        const double inG = inGain.v, outG = outGain.v;
        const double repairEff = repairS.v;
        const double cleanEff  = std::min (cleanS.v, 1.5);
        const double essOn     = essS.v;

        // Nivel de pico de referencia (ataque instantaneo, caida lenta), enlazado entre canales.
        // Asi "Reparar" actua igual sin importar a que nivel llegue la voz.
        {
            double pk = 0.0;
            for (int ch = 0; ch < numCh; ++ch)
                pk = std::max (pk, std::abs ((double) io[ch][idx]) * inG);
            rho = std::max ({ pk, rho * rhoDecay, kRhoFloor });
        }

        // --- Pasada 1: retardo del seco, ganancia, reparacion, bandas, envolventes
        double sumH = 0.0, sumR = 0.0, sumE = 0.0;
        for (int ch = 0; ch < numCh; ++ch)
        {
            Chan& c = chan[ch];
            const double in = (double) io[ch][idx];

            c.dryBuf[c.dryPos] = (float) in;
            c.dryOut = (double) c.dryBuf[(c.dryPos - kLatency) & (kDryBufSize - 1)];
            c.dryPos = (c.dryPos + 1) & (kDryBufSize - 1);

            double v = in * inG;

            // Reparar: expansor de picos relativo al nivel (inverso aproximado de una
            // saturacion tipo tanh). k ~ profundidad de la saturacion original.
            if (repairEff > 1e-4)
            {
                const double k = std::min (0.97, 0.93 * repairEff);
                v = rho * std::atanh (clampd (k * v / rho, -0.995, 0.995)) / k;
            }

            c.v  = v;
            c.hb = c.bpH.process (v);
            const double rb = c.bpR.process (v);
            c.eb = c.bpE.process (v);

            c.envH += ((std::abs (c.hb) > c.envH) ? envAttack : envRelease) * (std::abs (c.hb) - c.envH);
            c.envR += ((std::abs (rb)   > c.envR) ? envAttack : envRelease) * (std::abs (rb)   - c.envR);
            c.envE += ((std::abs (c.eb) > c.envE) ? envAttack : envRelease) * (std::abs (c.eb) - c.envE);

            sumH += c.envH; sumR += c.envR; sumE += c.envE;
        }

        const double eH = sumH / numCh, eR = sumR / numCh + 2e-4, eE = sumE / numCh;

        // --- Ganancias dinamicas (enlazadas entre canales)
        double dbH = 0.0, dbE = 0.0;
        if (cleanEff > 1e-4)
        {
            const double ratio = eH / eR;
            if (ratio > kThresholdHarsh)
                dbH = std::min (14.0, 20.0 * std::log10 (ratio / kThresholdHarsh) * 0.6 * cleanEff);
        }
        if (essOn > 1e-3)
        {
            const double ratio = eE / eR;
            if (ratio > kThresholdEss)
                dbE = std::min (10.0, 20.0 * std::log10 (ratio / kThresholdEss) * 0.7 * essOn);
        }
        const double gHt = dbToGain (-dbH), gEt = dbToGain (-dbE);
        gHSmooth += 0.05 * (gHt - gHSmooth);
        gESmooth += 0.05 * (gEt - gESmooth);

        // --- Pasada 2: resto de la cadena
        for (int ch = 0; ch < numCh; ++ch)
        {
            Chan& c = chan[ch];

            double v = c.v - (1.0 - gHSmooth) * c.hb - (1.0 - gESmooth) * c.eb;

            v = c.harshBell.process (v);
            v = c.lp.process (v);
            v = c.mud.process (v);
            v = c.pres.process (v);
            v = c.air.process (v);

            // Cuerpo: shelf de graves + armonicos generados en la banda grave
            {
                const double L  = c.bodyLP.process (c.bodyHP.process (v));
                const double sH = std::tanh (3.0 * L + 0.3) - kTanh03;
                const double extra = sH / kBodySlope - L;
                const double bd = clampd (bodyS.v, 0.0, 1.0);
                v = c.bodyShelf.process (v) + 0.8 * bd * extra;
            }

            // Saturacion con sobremuestreo x2
            v = (double) c.os.process ((float) v, [this] (float s)
            {
                if (satMixF <= 1e-6f)
                    return s;
                const float y = (std::tanh (driveF * s + biasF) - tanhBiasF) * compF;
                return s + satMixF * (y - s);
            });

            v = c.dc.process (v);
            const double wet = v * outG;

            const double mix = mixS.v;
            double out = c.dryOut * (1.0 - mix) + wet * mix;
            out = c.dryOut * bypassS.v + out * (1.0 - bypassS.v);

            if (! (std::abs (out) < 1.0e6)) // NaN, Inf o valor absurdo
            {
                out = 0.0;
                needReset = true;
            }

            io[ch][idx] = (float) out;
        }
    }

    static constexpr double kThresholdHarsh = 0.22;
    static constexpr double kThresholdEss   = 0.20;
    static constexpr double kTanh03    = 0.29131261245159090; // tanh(0.3)
    static constexpr double kBodySlope = 3.0 * (1.0 - kTanh03 * kTanh03);

    double fs = 44100.0;
    int nch = 2;
    bool firstParams = true;
    bool needReset = false;

    static constexpr double kRhoFloor = 0.02; // -34 dBFS: por debajo, Reparar es lineal

    double smoothCoef = 0.1, envAttack = 0.01, envRelease = 0.001;
    double gHSmooth = 1.0, gESmooth = 1.0;
    double rho = kRhoFloor, rhoDecay = 0.9999;

    Smoothed inGain, outGain, repairS, cleanS, clarityS, bodyS, satS, mixS, bypassS, essS;

    float satMixF = 0.0f, driveF = 1.0f, biasF = 0.0f, tanhBiasF = 0.0f, compF = 1.0f;

    Chan chan[kMaxChannels];
};

} // namespace rescate
