#include <jni.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <complex>
#include <cstring>

namespace {

constexpr float PI_F = 3.14159265358979323846f;

struct Biquad {
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f;
    float z1 = 0.f, z2 = 0.f;

    void reset() { z1 = z2 = 0.f; }

    inline float process(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void processBlock(float* buf, int n) {
        for (int i = 0; i < n; ++i) buf[i] = process(buf[i]);
    }

    static Biquad lowpass(float fs, float f0, float Q = 0.70710678f) {
        Biquad q;
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / (2.f * Q);
        float a0 = 1.f + alpha;
        q.b0 = (1.f - cs) * 0.5f / a0;
        q.b1 = (1.f - cs) / a0;
        q.b2 = q.b0;
        q.a1 = (-2.f * cs) / a0;
        q.a2 = (1.f - alpha) / a0;
        return q;
    }

    static Biquad highpass(float fs, float f0, float Q = 0.70710678f) {
        Biquad q;
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / (2.f * Q);
        float a0 = 1.f + alpha;
        q.b0 = (1.f + cs) * 0.5f / a0;
        q.b1 = -(1.f + cs) / a0;
        q.b2 = q.b0;
        q.a1 = (-2.f * cs) / a0;
        q.a2 = (1.f - alpha) / a0;
        return q;
    }

    static Biquad bandpass(float fs, float f0, float Q) {
        Biquad q;
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / (2.f * Q);
        float a0 = 1.f + alpha;
        q.b0 = alpha / a0;
        q.b1 = 0.f;
        q.b2 = -alpha / a0;
        q.a1 = (-2.f * cs) / a0;
        q.a2 = (1.f - alpha) / a0;
        return q;
    }

    static Biquad peak(float fs, float f0, float gainDb, float Q) {
        Biquad q;
        float A = std::pow(10.f, gainDb / 40.f);
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / (2.f * Q);
        float a0 = 1.f + alpha / A;
        q.b0 = (1.f + alpha * A) / a0;
        q.b1 = (-2.f * cs) / a0;
        q.b2 = (1.f - alpha * A) / a0;
        q.a1 = (-2.f * cs) / a0;
        q.a2 = (1.f - alpha / A) / a0;
        return q;
    }

    static Biquad lowShelf(float fs, float f0, float gainDb, float S = 0.7f) {
        Biquad q;
        float A = std::pow(10.f, gainDb / 40.f);
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / 2.f * std::sqrt((A + 1.f / A) * (1.f / S - 1.f) + 2.f);
        float sq = 2.f * std::sqrt(A) * alpha;
        float a0 = (A + 1.f) + (A - 1.f) * cs + sq;
        q.b0 = A * ((A + 1.f) - (A - 1.f) * cs + sq) / a0;
        q.b1 = 2.f * A * ((A - 1.f) - (A + 1.f) * cs) / a0;
        q.b2 = A * ((A + 1.f) - (A - 1.f) * cs - sq) / a0;
        q.a1 = -2.f * ((A - 1.f) + (A + 1.f) * cs) / a0;
        q.a2 = ((A + 1.f) + (A - 1.f) * cs - sq) / a0;
        return q;
    }

    static Biquad highShelf(float fs, float f0, float gainDb, float S = 0.7f) {
        Biquad q;
        float A = std::pow(10.f, gainDb / 40.f);
        float w0 = 2.f * PI_F * f0 / fs;
        float cs = std::cos(w0), sn = std::sin(w0);
        float alpha = sn / 2.f * std::sqrt((A + 1.f / A) * (1.f / S - 1.f) + 2.f);
        float sq = 2.f * std::sqrt(A) * alpha;
        float a0 = (A + 1.f) - (A - 1.f) * cs + sq;
        q.b0 = A * ((A + 1.f) + (A - 1.f) * cs + sq) / a0;
        q.b1 = -2.f * A * ((A - 1.f) + (A + 1.f) * cs) / a0;
        q.b2 = A * ((A + 1.f) + (A - 1.f) * cs - sq) / a0;
        q.a1 = 2.f * ((A - 1.f) - (A + 1.f) * cs) / a0;
        q.a2 = ((A + 1.f) - (A - 1.f) * cs - sq) / a0;
        return q;
    }
};

void fftInPlace(std::vector<std::complex<float>>& a, bool inverse) {
    int n = (int)a.size();
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = 2.f * PI_F / len * (inverse ? 1.f : -1.f);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1.f, 0.f);
            for (int j = 0; j < len / 2; j++) {
                auto u = a[i + j];
                auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
    if (inverse) {
        float invN = 1.f / n;
        for (auto& x : a) x *= invN;
    }
}

void envelopeFollower(const float* x, float* env, int n, float attMs, float relMs, float sr) {
    float aAtt = std::exp(-1.f / std::max(1.f, attMs * 0.001f * sr));
    float aRel = std::exp(-1.f / std::max(1.f, relMs * 0.001f * sr));
    float cur = 0.f;
    for (int i = 0; i < n; ++i) {
        float r = std::fabs(x[i]);
        cur = (r > cur) ? (aAtt * cur + (1.f - aAtt) * r) : (aRel * cur + (1.f - aRel) * r);
        env[i] = cur;
    }
}

void applyCompressor(float* buf, int n, float threshDb, float ratio, float attMs, float relMs, float sr) {
    std::vector<float> env(n);
    envelopeFollower(buf, env.data(), n, attMs, relMs, sr);
    float slope = 1.f - 1.f / ratio;
    for (int i = 0; i < n; ++i) {
        float db = 20.f * std::log10(env[i] + 1e-8f);
        if (db > threshDb) {
            float gr = -(db - threshDb) * slope;
            buf[i] *= std::pow(10.f, gr / 20.f);
        }
    }
}

void applyCompressorStereo(float* L, float* R, int n, float threshDb, float ratio, float attMs, float relMs, float sr) {
    std::vector<float> mono(n), env(n);
    for (int i = 0; i < n; ++i) mono[i] = std::max(std::fabs(L[i]), std::fabs(R[i]));
    envelopeFollower(mono.data(), env.data(), n, attMs, relMs, sr);
    float slope = 1.f - 1.f / ratio;
    for (int i = 0; i < n; ++i) {
        float db = 20.f * std::log10(env[i] + 1e-8f);
        if (db > threshDb) {
            float g = std::pow(10.f, (-(db - threshDb) * slope) / 20.f);
            L[i] *= g;
            R[i] *= g;
        }
    }
}

void synthesizeHfAir(const float* in, float* out, int n, float sr, float fLow, float fHigh, float amount, float gateThresh) {
    float fCenterSrc = std::sqrt(6500.f * 13800.f);
    float qSrc = fCenterSrc / (13800.f - 6500.f);
    Biquad bpSrc = Biquad::bandpass(sr, fCenterSrc, qSrc);

    float fCenterOut = std::sqrt(fLow * fHigh);
    float qOut = fCenterOut / std::max(100.f, fHigh - fLow);
    Biquad bpOut = Biquad::bandpass(sr, fCenterOut, qOut);

    std::vector<float> drv(n), env(n), hf(n);
    for (int i = 0; i < n; ++i) {
        float d = bpSrc.process(in[i]);
        drv[i] = d;
        float harm = std::tanh(2.8f * d) + 0.30f * d * d * (d >= 0.f ? 1.f : -1.f);
        hf[i] = bpOut.process(harm);
    }
    envelopeFollower(drv.data(), env.data(), n, 1.5f, 25.f, sr);
    for (int i = 0; i < n; ++i) {
        float gate = std::clamp((env[i] - gateThresh) / (gateThresh * 3.f + 1e-9f), 0.f, 1.f);
        out[i] += hf[i] * gate * amount;
    }
}

// Simple Schroeder stereo reverb
void applySimpleReverb(const float* inL, const float* inR, float* outL, float* outR, int n, float sr, float roomScale, float wet) {
    const int dL[4] = {
        (int)(0.0297f * sr * roomScale),
        (int)(0.0371f * sr * roomScale),
        (int)(0.0411f * sr * roomScale),
        (int)(0.0437f * sr * roomScale)
    };
    const int dR[4] = {
        dL[0] + 23, dL[1] + 29, dL[2] + 31, dL[3] + 37
    };
    std::vector<std::vector<float>> bufL(4), bufR(4);
    for (int k = 0; k < 4; ++k) {
        bufL[k].assign(std::max(16, dL[k]), 0.f);
        bufR[k].assign(std::max(16, dR[k]), 0.f);
    }
    int idxL[4] = {0, 0, 0, 0}, idxR[4] = {0, 0, 0, 0};
    float fb = 0.72f, lpL[4] = {0}, lpR[4] = {0};
    for (int i = 0; i < n; ++i) {
        float sL = 0.f, sR = 0.f;
        for (int k = 0; k < 4; ++k) {
            float yL = bufL[k][idxL[k]];
            lpL[k] = 0.55f * yL + 0.45f * lpL[k];
            bufL[k][idxL[k]] = inL[i] + lpL[k] * fb;
            if (++idxL[k] >= (int)bufL[k].size()) idxL[k] = 0;
            sL += yL;

            float yR = bufR[k][idxR[k]];
            lpR[k] = 0.55f * yR + 0.45f * lpR[k];
            bufR[k][idxR[k]] = inR[i] + lpR[k] * fb;
            if (++idxR[k] >= (int)bufR[k].size()) idxR[k] = 0;
            sR += yR;
        }
        outL[i] += sL * 0.25f * wet;
        outR[i] += sR * 0.25f * wet;
    }
}

void declipAndDeclick(float* L, float* R, int n, bool doDeclip, bool doDeclick) {
    // DC offset removal
    double sumL = 0.0, sumR = 0.0;
    for (int i = 0; i < n; ++i) { sumL += L[i]; sumR += R[i]; }
    float mL = (float)(sumL / std::max(1, n));
    float mR = (float)(sumR / std::max(1, n));
    for (int i = 0; i < n; ++i) { L[i] -= mL; R[i] -= mR; }

    auto fixChannel = [&](float* ch) {
        if (doDeclip) {
            int i = 4;
            while (i < n - 5) {
                if (std::fabs(ch[i]) >= 0.945f) {
                    int s = i;
                    while (i < n - 5 && std::fabs(ch[i]) >= 0.945f && (i - s) < 32) ++i;
                    int e = i;
                    if (e - s <= 32) {
                        float a = ch[s - 1], b = ch[e];
                        float slopeA = ch[s - 1] - ch[s - 2];
                        float slopeB = ch[e + 1] - ch[e];
                        float sign = (a >= 0.f) ? 1.f : -1.f;
                        for (int k = s; k < e; ++k) {
                            float t = (float)(k - s + 1) / (float)(e - s + 1);
                            float arc = std::sin(t * PI_F) * 0.08f * sign;
                            float val = a * (1.f - t) + b * t + 0.25f * (slopeA * (1.f - t) - slopeB * t) + arc;
                            ch[k] = std::clamp(val, -1.35f, 1.35f);
                        }
                    }
                } else {
                    ++i;
                }
            }
        }
        if (doDeclick && n > 100) {
            for (int i = 6; i < n - 6; ++i) {
                float d2 = std::fabs(ch[i] - 0.5f * (ch[i - 1] + ch[i + 1]));
                float loc = 0.25f * (std::fabs(ch[i - 3]) + std::fabs(ch[i - 2]) + std::fabs(ch[i + 2]) + std::fabs(ch[i + 3])) + 1e-4f;
                if (d2 > 0.35f && d2 / loc > 12.f) {
                    ch[i] = 0.5f * (ch[i - 2] + ch[i + 2]);
                }
            }
        }
    };
    fixChannel(L);
    fixChannel(R);
}

void fractionalDelay(const float* in, float* out, int n, float delaySamp) {
    if (std::fabs(delaySamp) < 1e-4f) {
        std::memcpy(out, in, n * sizeof(float));
        return;
    }
    for (int i = 0; i < n; ++i) {
        float pos = (float)i - delaySamp;
        if (pos < 0.f || pos >= (float)(n - 1)) {
            out[i] = 0.f;
        } else {
            int i0 = (int)pos;
            float frac = pos - (float)i0;
            out[i] = in[i0] * (1.f - frac) + in[i0 + 1] * frac;
        }
    }
}

void shiftDelay(const float* in, float* out, int n, float ms, float sr) {
    int d = (int)std::round(ms * 0.001f * sr);
    if (d <= 0) {
        std::memcpy(out, in, n * sizeof(float));
        return;
    }
    std::memset(out, 0, std::min(d, n) * sizeof(float));
    if (d < n) std::memcpy(out + d, in, (n - d) * sizeof(float));
}

} // namespace

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_remasterstudio_app_NativeDsp_processChunk(
        JNIEnv* env,
        jobject /* thiz */,
        jfloatArray interleavedIn,
        jint numFrames,
        jint sampleRateIn,
        jfloat vocalBoostDb,
        jfloat airAmount,
        jfloat punchAmount,
        jfloat targetLufs,
        jboolean doDeclip,
        jboolean doDeclick,
        jboolean exportStereo,
        jboolean export360) {

    jfloat* inPtr = env->GetFloatArrayElements(interleavedIn, nullptr);
    std::vector<float> L_in(numFrames), R_in(numFrames);
    for (int i = 0; i < numFrames; ++i) {
        L_in[i] = inPtr[i * 2];
        R_in[i] = inPtr[i * 2 + 1];
    }
    env->ReleaseFloatArrayElements(interleavedIn, inPtr, JNI_ABORT);

    // Resample to 44100 Hz if needed
    const float sr = 44100.f;
    int n = numFrames;
    std::vector<float> L, R;
    if (sampleRateIn != 44100 && sampleRateIn > 0) {
        n = std::max(1, (int)((double)numFrames * 44100.0 / (double)sampleRateIn));
        L.resize(n);
        R.resize(n);
        double ratio = (double)(numFrames - 1) / std::max(1, n - 1);
        for (int i = 0; i < n; ++i) {
            double pos = i * ratio;
            int i0 = (int)pos;
            int i1 = std::min(numFrames - 1, i0 + 1);
            float f = (float)(pos - i0);
            L[i] = L_in[i0] * (1.f - f) + L_in[i1] * f;
            R[i] = R_in[i0] * (1.f - f) + R_in[i1] * f;
        }
    } else {
        L = std::move(L_in);
        R = std::move(R_in);
    }

    declipAndDeclick(L.data(), R.data(), n, doDeclip, doDeclick);
    float pkIn = 0.f;
    for (int i = 0; i < n; ++i) pkIn = std::max(pkIn, std::max(std::fabs(L[i]), std::fabs(R[i])));
    if (pkIn > 0.85f) {
        float sc = 0.80f / pkIn;
        for (int i = 0; i < n; ++i) { L[i] *= sc; R[i] *= sc; }
    }

    // 1. Bass / Hi crossover @ 140 Hz (4th order = 2 cascaded biquads)
    std::vector<float> b_m(n), mid(n), side(n);
    Biquad lpB1 = Biquad::lowpass(sr, 140.f), lpB2 = Biquad::lowpass(sr, 140.f);
    Biquad hpL1 = Biquad::highpass(sr, 140.f), hpL2 = Biquad::highpass(sr, 140.f);
    Biquad hpR1 = Biquad::highpass(sr, 140.f), hpR2 = Biquad::highpass(sr, 140.f);
    for (int i = 0; i < n; ++i) {
        b_m[i] = lpB2.process(lpB1.process(0.5f * (L[i] + R[i])));
        float hL = hpL2.process(hpL1.process(L[i]));
        float hR = hpR2.process(hpR1.process(R[i]));
        mid[i] = 0.5f * (hL + hR);
        side[i] = 0.5f * (hL - hR);
    }

    // 2. STFT HPSS + Vocal separation (N=1024, hop=512)
    constexpr int FFT_N = 1024;
    constexpr int HOP = 512;
    constexpr int BINS = FFT_N / 2 + 1;
    std::vector<float> win(FFT_N);
    for (int i = 0; i < FFT_N; ++i) win[i] = 0.5f * (1.f - std::cos(2.f * PI_F * i / FFT_N));

    int nFrames = std::max(1, (n - FFT_N) / HOP + 1);
    std::vector<float> mm(nFrames * BINS, 0.f), ms(nFrames * BINS, 0.f);
    std::vector<std::complex<float>> specM(nFrames * BINS);
    std::vector<std::complex<float>> buf(FFT_N);

    for (int f = 0; f < nFrames; ++f) {
        int off = f * HOP;
        for (int i = 0; i < FFT_N; ++i) {
            float s = (off + i < n) ? mid[off + i] : 0.f;
            buf[i] = std::complex<float>(s * win[i], 0.f);
        }
        fftInPlace(buf, false);
        for (int k = 0; k < BINS; ++k) {
            specM[f * BINS + k] = buf[k];
            mm[f * BINS + k] = std::abs(buf[k]);
        }

        for (int i = 0; i < FFT_N; ++i) {
            float s = (off + i < n) ? side[off + i] : 0.f;
            buf[i] = std::complex<float>(s * win[i], 0.f);
        }
        fftInPlace(buf, false);
        for (int k = 0; k < BINS; ++k) ms[f * BINS + k] = std::abs(buf[k]);
    }

    // Separable O(1)-like box filter for H (time=15) and P (freq=15)
    std::vector<float> v_m(n, 0.f), d_m(n, 0.f), wSum(n, 0.f);
    std::vector<std::complex<float>> bufV(FFT_N), bufD(FFT_N);
    const float df = sr / FFT_N;

    for (int f = 0; f < nFrames; ++f) {
        int f0 = std::max(0, f - 7), f1 = std::min(nFrames - 1, f + 7);
        for (int k = 0; k < BINS; ++k) {
            int k0 = std::max(0, k - 7), k1 = std::min(BINS - 1, k + 7);
            float hAcc = 0.f, pAcc = 0.f;
            for (int ff = f0; ff <= f1; ++ff) hAcc += mm[ff * BINS + k];
            for (int kk = k0; kk <= k1; ++kk) pAcc += mm[f * BINS + kk];
            float H = hAcc / (float)(f1 - f0 + 1);
            float P = pAcc / (float)(k1 - k0 + 1);
            float mh = (H * H) / (H * H + P * P + 1e-10f);
            float mp = 1.f - mh;

            float freq = k * df;
            float vb = (freq >= 130.f && freq <= 11500.f) ? 1.f : 0.f;
            float mVal = mm[f * BINS + k];
            float sVal = ms[f * BINS + k] * 1.35f;
            float cr = (mVal * mVal) / (mVal * mVal + sVal * sVal + 1e-10f);
            float mv = mh * cr * vb;

            auto Z = specM[f * BINS + k];
            bufV[k] = Z * mv;
            bufD[k] = Z * mp;
            if (k > 0 && k < BINS - 1) {
                bufV[FFT_N - k] = std::conj(bufV[k]);
                bufD[FFT_N - k] = std::conj(bufD[k]);
            }
        }
        fftInPlace(bufV, true);
        fftInPlace(bufD, true);
        int off = f * HOP;
        for (int i = 0; i < FFT_N && off + i < n; ++i) {
            v_m[off + i] += bufV[i].real() * win[i];
            d_m[off + i] += bufD[i].real() * win[i];
            wSum[off + i] += win[i] * win[i];
        }
    }
    std::vector<float> oL(n), oR(n);
    for (int i = 0; i < n; ++i) {
        float ws = std::max(1e-4f, wSum[i]);
        v_m[i] /= ws;
        d_m[i] /= ws;
        float oth_m = mid[i] - v_m[i] - d_m[i];
        oL[i] = oth_m + side[i];
        oR[i] = oth_m - side[i];
    }

    // 3. Vocal processing (mono -> stereo + reverb)
    {
        Biquad bpH = Biquad::bandpass(sr, 3660.f, 1.8f);
        Biquad bpE = Biquad::bandpass(sr, 7540.f, 1.9f);
        std::vector<float> hb(n), eb(n), eh(n), ee(n);
        for (int i = 0; i < n; ++i) {
            hb[i] = bpH.process(v_m[i]);
            eb[i] = bpE.process(v_m[i]);
        }
        envelopeFollower(hb.data(), eh.data(), n, 2.f, 35.f, sr);
        envelopeFollower(eb.data(), ee.data(), n, 1.f, 25.f, sr);
        for (int i = 0; i < n; ++i) {
            float oh = std::max(0.f, 20.f * std::log10(eh[i] + 1e-9f) + 22.f);
            float oe = std::max(0.f, 20.f * std::log10(ee[i] + 1e-9f) + 25.f);
            v_m[i] -= hb[i] * (1.f - std::pow(10.f, -std::min(oh * 0.45f, 3.8f) / 20.f))
                    + eb[i] * (1.f - std::pow(10.f, -std::min(oe * 0.55f, 4.5f) / 20.f));
        }
        Biquad v1 = Biquad::highpass(sr, 115.f);
        Biquad v2 = Biquad::peak(sr, 265.f, -2.0f, 1.4f);
        Biquad v3 = Biquad::peak(sr, 2400.f, 1.6f, 1.1f);
        Biquad v4 = Biquad::peak(sr, 4500.f, 1.8f, 1.2f);
        Biquad v5 = Biquad::highShelf(sr, 9200.f, 2.6f * airAmount, 0.7f);
        float vGain = std::pow(10.f, (1.0f + vocalBoostDb) / 20.f);
        for (int i = 0; i < n; ++i) {
            float x = v5.process(v4.process(v3.process(v2.process(v1.process(v_m[i])))));
            v_m[i] = x * vGain;
        }
        applyCompressor(v_m.data(), n, -21.f, 2.3f, 12.f, 110.f, sr);
        if (airAmount > 0.05f) {
            synthesizeHfAir(v_m.data(), v_m.data(), n, sr, 13600.f, 18800.f, 0.24f * airAmount, 0.0035f);
        }
    }
    std::vector<float> vL = v_m, vR = v_m;
    applySimpleReverb(v_m.data(), v_m.data(), vL.data(), vR.data(), n, sr, 0.85f, 0.045f);

    // 4. Drums processing
    {
        std::vector<float> ef(n), es(n);
        envelopeFollower(d_m.data(), ef.data(), n, 1.2f, 22.f, sr);
        envelopeFollower(d_m.data(), es.data(), n, 18.f, 90.f, sr);
        Biquad d1 = Biquad::highpass(sr, 30.f);
        Biquad d2 = Biquad::peak(sr, 330.f, -2.5f, 1.5f);
        Biquad d3 = Biquad::peak(sr, 4200.f, 1.4f, 1.2f);
        Biquad d4 = Biquad::highShelf(sr, 9800.f, 2.0f * airAmount, 0.7f);
        for (int i = 0; i < n; ++i) {
            float punchDb = std::clamp((ef[i] - es[i]) / (es[i] + 0.004f), 0.f, 1.f) * 2.5f * punchAmount;
            float x = d_m[i] * std::pow(10.f, punchDb / 20.f);
            d_m[i] = d4.process(d3.process(d2.process(d1.process(x))));
        }
        applyCompressor(d_m.data(), n, -16.f, 2.0f, 22.f, 85.f, sr);
        if (airAmount > 0.05f) {
            synthesizeHfAir(d_m.data(), d_m.data(), n, sr, 13800.f, 19200.f, 0.24f * airAmount, 0.0025f);
        }
    }

    // 5. Bass processing
    {
        Biquad b1 = Biquad::highpass(sr, 32.f);
        Biquad b2 = Biquad::peak(sr, 85.f, 1.4f * punchAmount, 1.1f);
        for (int i = 0; i < n; ++i) b_m[i] = b2.process(b1.process(b_m[i]));
        applyCompressor(b_m.data(), n, -19.f, 2.6f, 18.f, 120.f, sr);
    }

    // 6. Instruments processing
    {
        Biquad o1L = Biquad::highpass(sr, 85.f), o1R = o1L;
        Biquad o2L = Biquad::peak(sr, 280.f, -2.0f, 1.2f), o2R = o2L;
        Biquad o3L = Biquad::peak(sr, 3600.f, 1.1f, 1.0f), o3R = o3L;
        Biquad o4L = Biquad::highShelf(sr, 9500.f, 2.0f * airAmount, 0.7f), o4R = o4L;
        for (int i = 0; i < n; ++i) {
            oL[i] = o4L.process(o3L.process(o2L.process(o1L.process(oL[i]))));
            oR[i] = o4R.process(o3R.process(o2R.process(o1R.process(oR[i]))));
        }
        if (airAmount > 0.05f) {
            synthesizeHfAir(oL.data(), oL.data(), n, sr, 13800.f, 18800.f, 0.20f * airAmount, 0.003f);
            synthesizeHfAir(oR.data(), oR.data(), n, sr, 13800.f, 18800.f, 0.20f * airAmount, 0.003f);
        }
    }

    float lufsGainDb = std::clamp(targetLufs - (-15.0f), -4.0f, 10.0f);
    float gainLin = std::pow(10.f, lufsGainDb / 20.f);

    auto masterBus = [&](std::vector<float>& mL, std::vector<float>& mR) {
        Biquad m1L = Biquad::highpass(sr, 24.f), m1R = m1L;
        Biquad m2L = Biquad::lowShelf(sr, 75.f, 0.8f, 0.7f), m2R = m2L;
        Biquad m3L = Biquad::peak(sr, 270.f, -0.8f, 1.2f), m3R = m3L;
        Biquad m4L = Biquad::peak(sr, 3100.f, 0.8f, 1.1f), m4R = m4L;
        Biquad m5L = Biquad::highShelf(sr, 11000.f, 1.4f * airAmount, 0.7f), m5R = m5L;
        for (int i = 0; i < n; ++i) {
            mL[i] = m5L.process(m4L.process(m3L.process(m2L.process(m1L.process(mL[i])))));
            mR[i] = m5R.process(m4R.process(m3R.process(m2R.process(m1R.process(mR[i])))));
        }
        applyCompressorStereo(mL.data(), mR.data(), n, -15.5f, 1.55f, 30.f, 140.f, sr);
        float pk = 0.f;
        for (int i = 0; i < n; ++i) {
            mL[i] = std::tanh(mL[i] * gainLin * 0.92f) / 0.92f;
            mR[i] = std::tanh(mR[i] * gainLin * 0.92f) / 0.92f;
            pk = std::max(pk, std::max(std::fabs(mL[i]), std::fabs(mR[i])));
        }
        if (pk > 0.89f) {
            float sc = 0.89f / pk;
            for (int i = 0; i < n; ++i) { mL[i] *= sc; mR[i] *= sc; }
        }
    };

    std::vector<float> stL, stR, biL, biR;

    if (exportStereo) {
        stL.resize(n);
        stR.resize(n);
        Biquad pkV = Biquad::bandpass(sr, 2336.f, 0.8f);
        Biquad pkO = Biquad::bandpass(sr, 2336.f, 0.8f);
        Biquad hpS = Biquad::highpass(sr, 250.f);
        std::vector<float> vPk(n), vpEnv(n);
        for (int i = 0; i < n; ++i) vPk[i] = pkV.process(0.5f * (vL[i] + vR[i]));
        envelopeFollower(vPk.data(), vpEnv.data(), n, 6.f, 90.f, sr);
        for (int i = 0; i < n; ++i) {
            float om = 0.5f * (oL[i] + oR[i]);
            float os = 0.5f * (oL[i] - oR[i]);
            float dn = std::clamp((20.f * std::log10(vpEnv[i] + 1e-9f) + 34.f) / 18.f, 0.f, 1.f);
            float omSt = om - pkO.process(om) * (1.f - std::pow(10.f, (-2.f * dn) / 20.f));
            float osSt = os + hpS.process(os) * 0.16f;
            stL[i] = vL[i] * 1.06f + d_m[i] * 1.02f + b_m[i] + (omSt + osSt) * 0.98f;
            stR[i] = vR[i] * 1.06f + d_m[i] * 1.02f + b_m[i] + (omSt - osSt) * 0.98f;
        }
        masterBus(stL, stR);
    }

    if (export360) {
        std::vector<float> earlyL(n, 0.f), earlyR(n, 0.f), rearL(n, 0.f), rearR(n, 0.f);
        std::vector<float> eInL(n), eInR(n), rInL(n), rInR(n);
        for (int i = 0; i < n; ++i) {
            eInL[i] = vL[i] * 0.5f + oL[i] * 0.5f;
            eInR[i] = vR[i] * 0.5f + oR[i] * 0.5f;
            rInL[i] = vL[i] * 0.65f + oL[i] * 0.35f;
            rInR[i] = vR[i] * 0.65f + oR[i] * 0.35f;
        }
        applySimpleReverb(eInL.data(), eInR.data(), earlyL.data(), earlyR.data(), n, sr, 0.95f, 0.65f);
        applySimpleReverb(rInL.data(), rInR.data(), rearL.data(), rearR.data(), n, sr, 1.35f, 0.75f);

        biL.resize(n);
        biR.resize(n);
        for (int i = 0; i < n; ++i) {
            float vMid = 0.5f * (vL[i] + vR[i]);
            float cCh = vMid * 0.90f + d_m[i] * 0.22f;
            float lfe = b_m[i] * 0.85f;
            biL[i] = cCh * 0.75f + lfe * 0.72f;
            biR[i] = biL[i];
        }

        auto addPair = [&](float azDeg, const std::vector<float>& sL, const std::vector<float>& sR, bool isRear) {
            float th = azDeg * PI_F / 180.f;
            float hsDb = -7.8f * std::pow(std::sin(th), 1.25f);
            float atten = std::pow(10.f, -1.8f * std::sin(th) / 20.f);
            float dSamp = (0.0875f / 343.0f) * (th + std::sin(th)) * sr;

            Biquad hsL = Biquad::highShelf(sr, 1450.f, hsDb, 0.65f), hsR = hsL;
            std::vector<float> fL_raw(n), fR_raw(n), fL(n), fR(n);
            for (int i = 0; i < n; ++i) {
                fL_raw[i] = hsL.process(sL[i]) * atten;
                fR_raw[i] = hsR.process(sR[i]) * atten;
            }
            fractionalDelay(fL_raw.data(), fL.data(), n, dSamp);
            fractionalDelay(fR_raw.data(), fR.data(), n, dSamp);

            Biquad p1nL = Biquad::peak(sr, 6600.f, -3.4f, 1.1f), p1nR = p1nL, p1fL = p1nL, p1fR = p1nL;
            Biquad p2nL = Biquad::highShelf(sr, 10500.f, -1.6f, 0.7f), p2nR = p2nL, p2fL = p2nL, p2fR = p2nL;
            for (int i = 0; i < n; ++i) {
                float nL = sL[i] * 0.86f, nR = sR[i] * 0.86f;
                float ffL = fL[i], ffR = fR[i];
                if (isRear) {
                    nL = p2nL.process(p1nL.process(nL));
                    nR = p2nR.process(p1nR.process(nR));
                    ffL = p2fL.process(p1fL.process(ffL));
                    ffR = p2fR.process(p1fR.process(ffR));
                }
                biL[i] += nL + ffR;
                biR[i] += ffL + nR;
            }
        };

        std::vector<float> sL(n), sR(n), d1(n), d2(n), d3(n), d4(n);
        for (int i = 0; i < n; ++i) {
            sL[i] = d_m[i] * 0.9f + b_m[i] * 0.85f + oL[i] * 0.78f + vL[i] * 0.32f + earlyL[i] * 0.08f;
            sR[i] = d_m[i] * 0.9f + b_m[i] * 0.85f + oR[i] * 0.78f + vR[i] * 0.32f + earlyR[i] * 0.08f;
        }
        addPair(30.f, sL, sR, false);

        std::vector<float> oSide(n), negOSide(n);
        for (int i = 0; i < n; ++i) {
            oSide[i] = 0.5f * (oL[i] - oR[i]);
            negOSide[i] = -oSide[i];
        }
        shiftDelay(rearL.data(), d1.data(), n, 24.f, sr);
        shiftDelay(oSide.data(), d2.data(), n, 21.f, sr);
        shiftDelay(rearR.data(), d3.data(), n, 27.f, sr);
        shiftDelay(negOSide.data(), d4.data(), n, 23.f, sr);
        for (int i = 0; i < n; ++i) {
            sL[i] = d1[i] * 0.48f + d2[i] * 0.30f;
            sR[i] = d3[i] * 0.48f + d4[i] * 0.30f;
        }
        addPair(145.f, sL, sR, true);

        shiftDelay(oL.data(), d1.data(), n, 11.5f, sr);
        shiftDelay(earlyL.data(), d2.data(), n, 8.0f, sr);
        shiftDelay(oR.data(), d3.data(), n, 14.2f, sr);
        shiftDelay(earlyR.data(), d4.data(), n, 10.5f, sr);
        for (int i = 0; i < n; ++i) {
            sL[i] = oSide[i] * 0.70f + d1[i] * 0.35f + d2[i] * 0.30f;
            sR[i] = negOSide[i] * 0.70f + d3[i] * 0.35f + d4[i] * 0.30f;
        }
        addPair(105.f, sL, sR, true);

        masterBus(biL, biR);
    }

    // Pack result: [nFramesOut, stereoInterleaved..., binauralInterleaved...]
    int totalFloats = 1 + (exportStereo ? n * 2 : 0) + (export360 ? n * 2 : 0);
    std::vector<float> out(totalFloats);
    out[0] = (float)n;
    int pos = 1;
    if (exportStereo) {
        for (int i = 0; i < n; ++i) {
            out[pos++] = stL[i];
            out[pos++] = stR[i];
        }
    }
    if (export360) {
        for (int i = 0; i < n; ++i) {
            out[pos++] = biL[i];
            out[pos++] = biR[i];
        }
    }

    jfloatArray res = env->NewFloatArray(totalFloats);
    env->SetFloatArrayRegion(res, 0, totalFloats, out.data());
    return res;
}
