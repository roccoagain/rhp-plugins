#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Works out eight Fourier transforms of the same size at once, which takes little longer than one. For long transforms
// split into many short ones, so the work can be spread out over time (Bellows).
namespace dsp {
class ManyFft {
public:
    static constexpr int lanes = 8;

    // size: a power of two.
    void prepare(int size) {
        n = size;
        for (auto *v : {&spareRe, &spareIm})
            v->assign((size_t)n * lanes, 0.f);
        turnRe.resize((size_t)n);
        turnIm.resize((size_t)n);
        for (int i = 0; i < n; ++i) {
            const double a = -2 * 3.14159265358979323846 * i / n;
            turnRe[(size_t)i] = (float)std::cos(a);
            turnIm[(size_t)i] = (float)std::sin(a);
        }
    }
    // In place. Value i of transform k is at i * lanes + k. Swap re and im on the way in and out to go back, and divide
    // by the size.
    void run(float *re, float *im) {
        float *xr = re, *xi = im, *yr = spareRe.data(), *yi = spareIm.data();
        int left = n, stride = lanes;
        for (; left >= 4; left /= 4, stride *= 4) {
            pass(xr, xi, yr, yi, left / 4, stride);
            std::swap(xr, yr);
            std::swap(xi, yi);
        }
        if (left == 2) {
            for (int q = 0; q < stride; ++q) {
                const float ar = xr[q], ai = xi[q], br = xr[q + stride], bi = xi[q + stride];
                yr[q] = ar + br;
                yi[q] = ai + bi;
                yr[q + stride] = ar - br;
                yi[q + stride] = ai - bi;
            }
            std::swap(xr, yr);
            std::swap(xi, yi);
        }
        if (xr != re) {
            std::copy_n(xr, n * lanes, re);
            std::copy_n(xi, n * lanes, im);
        }
    }

private:
    // One step of four at a time. The result comes out in order, so there is no shuffling at the end.
    void pass(const float *__restrict xr, const float *__restrict xi, float *__restrict yr, float *__restrict yi, int m,
              int stride) const {
        for (int p = 0; p < m; ++p) {
            const int turn = p * (n / (4 * m)), a = p * stride, b = a + m * stride, c = b + m * stride,
                      d = c + m * stride, to = 4 * p * stride;
            const float r1 = turnRe[(size_t)turn], i1 = turnIm[(size_t)turn], r2 = turnRe[(size_t)turn * 2],
                        i2 = turnIm[(size_t)turn * 2], r3 = turnRe[(size_t)turn * 3], i3 = turnIm[(size_t)turn * 3];
            for (int q = 0; q < stride; ++q) {
                const float sr = xr[a + q] + xr[c + q], si = xi[a + q] + xi[c + q], dr = xr[a + q] - xr[c + q],
                            di = xi[a + q] - xi[c + q], tr = xr[b + q] + xr[d + q], ti = xi[b + q] + xi[d + q],
                            er = xr[b + q] - xr[d + q], ei = xi[b + q] - xi[d + q];
                const float ur = dr + ei, ui = di - er, vr = sr - tr, vi = si - ti, wr = dr - ei, wi = di + er;
                yr[to + q] = sr + tr;
                yi[to + q] = si + ti;
                yr[to + stride + q] = ur * r1 - ui * i1;
                yi[to + stride + q] = ur * i1 + ui * r1;
                yr[to + 2 * stride + q] = vr * r2 - vi * i2;
                yi[to + 2 * stride + q] = vr * i2 + vi * r2;
                yr[to + 3 * stride + q] = wr * r3 - wi * i3;
                yi[to + 3 * stride + q] = wr * i3 + wi * r3;
            }
        }
    }
    int n = 0;
    std::vector<float> spareRe, spareIm, turnRe, turnIm;
};
} // namespace dsp
