// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Post.h"
#include <algorithm>

namespace skyloom
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kEqInterval = 32;
double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

double mixCurveDry (double m) { return m <= 0.5 ? 1.0 : std::pow (2.0 * (1.0 - m), 1.5); }
double mixCurveWet (double m) { return m >= 0.5 ? 1.0 : std::pow (2.0 * m, 1.5); }
}

double mixDry (double m) { return mixCurveDry (m); }
double mixWet (double m) { return mixCurveWet (m); }

double mixToRatioMix (double m)
{
    const double d = mixCurveDry (m), w = mixCurveWet (m);
    return w / (d + w);
}

double ratioMixToMix (double x)
{
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    if (x <= 0.5) return 0.5 * std::pow (x / (1.0 - x), 2.0 / 3.0);
    return 1.0 - 0.5 * std::pow ((1.0 - x) / x, 2.0 / 3.0);
}

void Shelf::lowShelf (double fc, double db, double fs)
{
    const double A = std::pow (10.0, db / 40.0), w = 2.0 * kPi * std::min (fc, 0.49 * fs) / fs;
    const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    const double a0 = (A + 1) + (A - 1) * cw + sa;
    b0 = A * ((A + 1) - (A - 1) * cw + sa) / a0;
    b1 = 2 * A * ((A - 1) - (A + 1) * cw) / a0;
    b2 = A * ((A + 1) - (A - 1) * cw - sa) / a0;
    a1 = -2 * ((A - 1) + (A + 1) * cw) / a0;
    a2 = ((A + 1) + (A - 1) * cw - sa) / a0;
}

void Shelf::highShelf (double fc, double db, double fs)
{
    const double A = std::pow (10.0, db / 40.0), w = 2.0 * kPi * std::min (fc, 0.49 * fs) / fs;
    const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    const double a0 = (A + 1) - (A - 1) * cw + sa;
    b0 = A * ((A + 1) + (A - 1) * cw + sa) / a0;
    b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0;
    b2 = A * ((A + 1) + (A - 1) * cw - sa) / a0;
    a1 = 2 * ((A - 1) - (A + 1) * cw) / a0;
    a2 = ((A + 1) - (A - 1) * cw - sa) / a0;
}

void rbjDesign (int type, double f, double q, double db, double fs, double c[5])
{
    const double w = 2.0 * kPi * std::min (f, 0.49 * fs) / fs, cw = std::cos (w), sw = std::sin (w);
    const double al = sw / (2.0 * std::max (0.05, q)), A = std::pow (10.0, db / 40.0);
    double b0, b1, b2, a0, a1, a2;
    switch (type)
    {
        case kFiltHighpass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
        case kFiltLowpass: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
        case kFiltPeak: b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break;
        case kFiltLowShelf:
        {
            const double sa = 2 * std::sqrt (A) * al;
            b0 = A * ((A + 1) - (A - 1) * cw + sa); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sa);
            a0 = (A + 1) + (A - 1) * cw + sa; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sa;
            break;
        }
        default:
        {
            const double sa = 2 * std::sqrt (A) * al;
            b0 = A * ((A + 1) + (A - 1) * cw + sa); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sa);
            a0 = (A + 1) - (A - 1) * cw + sa; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sa;
            break;
        }
    }
    c[0] = b0 / a0; c[1] = b1 / a0; c[2] = b2 / a0; c[3] = a1 / a0; c[4] = a2 / a0;
}

void EqStage::reset()
{
    std::fill (&z[0][0], &z[0][0] + 8, 0.0);
    mix = 0; count = 0; live = false;
}

void EqStage::process (double& l, double& r, int type, double f, double q, double db, bool on, double fs, double rampCoef)
{
    const double target = on ? 1.0 : 0.0;
    if (! live && ! on) return;
    if (! live)
    {
        rbjDesign (type, f, q, db, fs, to);
        std::copy (to, to + 5, from); std::copy (to, to + 5, cur);
        std::fill (&z[0][0], &z[0][0] + 8, 0.0);
        count = 0; live = true;
    }
    if (count == 0)
    {
        std::copy (to, to + 5, from);
        rbjDesign (type, f, q, db, fs, to);
    }
    const double t = (double) (count + 1) / kEqInterval;
    for (int i = 0; i < 5; ++i) cur[i] = from[i] + t * (to[i] - from[i]);
    count = count + 1 == kEqInterval ? 0 : count + 1;
    mix = target + rampCoef * (mix - target);
    if (! on && mix < 1e-6) { mix = 0; live = false; return; }
    double* x[2] = { &l, &r };
    for (int c = 0; c < 2; ++c)
    {
        double* zz = z[c];
        const double in = *x[c];
        const double y = cur[0] * in + cur[1] * zz[0] + cur[2] * zz[1] - cur[3] * zz[2] - cur[4] * zz[3];
        zz[1] = zz[0]; zz[0] = in; zz[3] = zz[2]; zz[2] = y;
        *x[c] = in + mix * (y - in);
    }
}

void Post::prepare (double rate, int variant)
{
    fs = rate;
    const size_t pre = (size_t) std::ceil ((kMaxPredelayMs / 1000.0 + 0.02) * fs) + 8;
    preL.assign (pre, 0.0);
    preR.assign (pre, 0.0);
    prePos = 0;
    alpha = 1.0 - std::exp (-(double) kBlock / (0.03 * fs));
    preAlpha = 1.0 - std::exp (-1.0 / (0.03 * fs));
    gainAlpha = 1.0 - std::exp (-1.0 / (0.01 * fs));
    eqRamp = std::exp (-1.0 / (0.015 * fs));
    static const double vlfMs[4] = { 41.3, 57.1, 73.9, 93.7 };
    for (int i = 0; i < 4; ++i)
    {
        vlfLen[i] = std::floor (vlfMs[i] * (1.0 + 0.043 * variant * (1.0 + 0.31 * i)) * fs / 1000.0);
        vlfBuf[i].assign ((size_t) vlfLen[i] + 1, 0.0);
    }
    rbjDesign (kFiltLowpass, 120.0, 0.7071067811865476, 0.0, fs, vlfLp);
}

void Post::targets (Smooth& t, const PostSettings& s) const
{
    t.loFreq = std::log (s.loShelfHz);
    t.loGain = s.loShelfDb;
    t.hiFreq = std::log (s.hiShelfHz);
    t.hiGain = s.hiShelfDb;
    t.width = s.width;
    t.vlfTime = s.vlfTime;
}

void Post::reset (const PostSettings& s)
{
    for (auto* b : { &preL, &preR }) std::fill (b->begin(), b->end(), 0.0);
    preDelay = s.predelayMs * fs / 1000.0;
    std::fill (&eqState[0][0], &eqState[0][0] + 16, 0.0);
    gateEnv = 0;
    for (int i = 0; i < 4; ++i) { std::fill (vlfBuf[i].begin(), vlfBuf[i].end(), 0.0); vlfPos[i] = 0; }
    std::fill (&vlfIn[0][0], &vlfIn[0][0] + 8, 0.0);
    std::fill (&vlfOut[0][0], &vlfOut[0][0] + 8, 0.0);
    for (auto& e : eq) e.reset();
    eqMasterMix = s.eqOn ? 1.0 : 0.0;
    updateBlock (s, true);
    vlfGain = vlfTarget;
}

void Post::updateBlock (const PostSettings& s, bool snap)
{
    Smooth t;
    targets (t, s);
    const double a = snap ? 1.0 : alpha;
    auto mv = [a] (double& v, double tg) { v += a * (tg - v); };
    mv (sm.loFreq, t.loFreq); mv (sm.loGain, t.loGain); mv (sm.hiFreq, t.hiFreq); mv (sm.hiGain, t.hiGain);
    mv (sm.width, t.width); mv (sm.vlfTime, t.vlfTime);
    for (int i = 0; i < 4; ++i) vlfG[i] = std::pow (10.0, -3.0 * vlfLen[i] / (fs * sm.vlfTime));
    vlfTarget = s.vlfOn ? dbToGain (s.vlfDb) : 0.0;
    eqLo.lowShelf (std::exp (sm.loFreq), sm.loGain, fs);
    eqHi.highShelf (std::exp (sm.hiFreq), sm.hiGain, fs);
    gateExp = 3.0 * s.gateAmount;
    gateAtt = 1.0 - std::exp (-1.0 / (s.gateAttackMs * 0.001 * fs));
    gateRel = 1.0 - std::exp (-1.0 / (s.gateReleaseMs * 0.001 * fs));
}

void Post::process (float* wetL, float* wetR, const float* sendL, const float* sendR, const float* keyL, const float* keyR,
                    int n, const PostSettings& s, const float* vlfDuck)
{
    const double gateThr = 1.0 / dbToGain (-36.0);
    const int preSize = (int) preL.size();
    const double preTarget = std::min (kMaxPredelayMs, std::max (0.0, s.predelayMs)) * fs / 1000.0;
    for (int start = 0; start < n; start += kBlock)
    {
        const int m = std::min (kBlock, n - start);
        updateBlock (s, false);
        const double wA = 0.5 * (1.0 + sm.width), wB = 0.5 * (1.0 - sm.width);
        const bool vlfRun = vlfTarget > 0.0 || vlfGain > 1e-9;
        for (int k = start; k < start + m; ++k)
        {
            double ol = wetL[k], orr = wetR[k];

            preDelay += preAlpha * (preTarget - preDelay);
            preL[(size_t) prePos] = sendL[k];
            preR[(size_t) prePos] = sendR[k];
            if (vlfRun)
            {
                double rp = prePos - preDelay;
                while (rp < 0) rp += preSize;
                const int ri = (int) rp;
                const double rf = rp - ri;
                const int rj = ri + 1 == preSize ? 0 : ri + 1;
                double in2[2] = { preL[(size_t) ri] + (preL[(size_t) rj] - preL[(size_t) ri]) * rf,
                                  preR[(size_t) ri] + (preR[(size_t) rj] - preR[(size_t) ri]) * rf };
                vlfGain += gainAlpha * (vlfTarget - vlfGain);
                double o[4];
                for (int c = 0; c < 2; ++c)
                {
                    double* zz = vlfIn[c];
                    const double y0 = vlfLp[0] * in2[c] + vlfLp[1] * zz[0] + vlfLp[2] * zz[1] - vlfLp[3] * zz[2] - vlfLp[4] * zz[3];
                    zz[1] = zz[0]; zz[0] = in2[c]; zz[3] = zz[2]; zz[2] = y0;
                    in2[c] = y0;
                }
                for (int i = 0; i < 4; ++i) o[i] = vlfBuf[i][(size_t) vlfPos[i]];
                const double hs = 0.5 * (o[0] + o[1] + o[2] + o[3]);
                for (int i = 0; i < 4; ++i)
                {
                    vlfBuf[i][(size_t) vlfPos[i]] = vlfG[i] * (o[i] - hs) + in2[i & 1];
                    vlfPos[i] = vlfPos[i] + 1 == (int) vlfBuf[i].size() ? 0 : vlfPos[i] + 1;
                }
                double vo[2] = { o[0] + o[2], o[1] + o[3] };
                for (int c = 0; c < 2; ++c)
                {
                    double* zz = vlfOut[c];
                    const double y0 = vlfLp[0] * vo[c] + vlfLp[1] * zz[0] + vlfLp[2] * zz[1] - vlfLp[3] * zz[2] - vlfLp[4] * zz[3];
                    zz[1] = zz[0]; zz[0] = vo[c]; zz[3] = zz[2]; zz[2] = y0;
                    vo[c] = y0;
                }
                const double vg = vlfDuck != nullptr ? vlfGain * vlfDuck[k] : vlfGain;
                pkVlf = std::max (pkVlf, vg * std::max (std::abs (vo[0]), std::abs (vo[1])));
                ol += vg * vo[0];
                orr += vg * vo[1];
            }
            prePos = prePos + 1 == preSize ? 0 : prePos + 1;

            double e[2] = { ol, orr };
            for (int c = 0; c < 2; ++c)
            {
                double* st = eqState[c];
                const double x0 = e[c];
                const double y0 = eqLo.b0 * x0 + eqLo.b1 * st[0] + eqLo.b2 * st[1] - eqLo.a1 * st[2] - eqLo.a2 * st[3];
                st[1] = st[0]; st[0] = x0; st[3] = st[2]; st[2] = y0;
                const double y1 = eqHi.b0 * y0 + eqHi.b1 * st[4] + eqHi.b2 * st[5] - eqHi.a1 * st[6] - eqHi.a2 * st[7];
                st[5] = st[4]; st[4] = y0; st[7] = st[6]; st[6] = y1;
                e[c] = y1;
            }
            double wl = wA * e[0] + wB * e[1], wr = wA * e[1] + wB * e[0];

            if (s.eqOn || eqMasterMix > 1e-6)
            {
                eqMasterMix = (s.eqOn ? 1.0 : 0.0) + eqRamp * (eqMasterMix - (s.eqOn ? 1.0 : 0.0));
                double a = wl, b = wr;
                for (int st = 0; st < 5; ++st)
                    eq[st].process (a, b, s.stageType[(size_t) st], s.stageHz[(size_t) st], s.stageQ[(size_t) st],
                                    s.stageDb[(size_t) st], s.stageOn[(size_t) st], fs, eqRamp);
                wl += eqMasterMix * (a - wl);
                wr += eqMasterMix * (b - wr);
                if (! s.eqOn && eqMasterMix < 1e-6) { eqMasterMix = 0; for (auto& st : eq) st.reset(); }
            }

            const double lev = std::max (std::abs ((double) keyL[k]), std::abs ((double) keyR[k]));
            gateEnv += (lev > gateEnv ? gateAtt : gateRel) * (lev - gateEnv);
            const double gate = gateExp > 0 ? std::pow (std::min (1.0, gateEnv * gateThr), gateExp) : 1.0;

            wetL[k] = (float) (gate * wl);
            wetR[k] = (float) (gate * wr);
        }
        for (auto& st : eqState)
            for (double& z : st)
                if (std::abs (z) < 1e-30) z = 0;
    }
}
}
