using System;
using System.Globalization;
using System.Numerics;

public static class InteractionQualification
{
    private const int Frames = 4096;
    private const double Tau = 2.0 * Math.PI;

    private static void Transform(Complex[] a, bool inverse = false)
    {
        for (int i = 1, j = 0; i < a.Length; i++)
        {
            int bit = a.Length >> 1;
            for (; (j & bit) != 0; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { Complex swap = a[i]; a[i] = a[j]; a[j] = swap; }
        }
        for (int size = 2; size <= a.Length; size <<= 1)
        {
            Complex step = Complex.FromPolarCoordinates(1, (inverse ? Tau : -Tau) / size);
            for (int left = 0; left < a.Length; left += size)
            {
                Complex rotation = Complex.One;
                for (int i = left; i < left + size / 2; i++, rotation *= step)
                {
                    int j = i + size / 2;
                    Complex other = a[j] * rotation;
                    a[j] = a[i] - other;
                    a[i] += other;
                }
            }
        }
        if (inverse)
            for (int i = 0; i < a.Length; ++i) a[i] /= a.Length;
    }

    // An exactly periodic, analytic sine fixture. Output at the specified rate is
    // ideal zero-delay FFT low-passed to base Nyquist before aligned decimation.
    private static Complex[] Spectrum(int aBin, int bBin, double depth, int factor, bool ring)
    {
        var samples = new Complex[Frames * factor];
        for (int i = 0; i < samples.Length; ++i)
        {
            double a = (Tau * aBin * i) / samples.Length;
            double b = Math.Sin((Tau * bBin * i) / samples.Length);
            samples[i] = ring ? Math.Sin(a) * b : Math.Sin(a + depth * b);
        }
        Transform(samples);
        var bins = new Complex[Frames / 2];
        for (int i = 0; i < bins.Length; ++i) bins[i] = samples[i] / samples.Length;
        return bins;
    }

    private static double Residual(Complex[] test, Complex[] reference, double sampleRate, bool dcBlock)
    {
        double error = 0, intended = 0;
        double pole = Math.Exp(-Tau * 5 / sampleRate);
        for (int bin = 0; bin < test.Length; ++bin)
        {
            Complex z = Complex.FromPolarCoordinates(1, -Tau * bin / Frames);
            Complex h = dcBlock ? (1 - z) / (1 - pole * z) : Complex.One;
            double weight = bin == 0 ? 1 : 2;
            double e = ((test[bin] - reference[bin]) * h).Magnitude;
            double r = (reference[bin] * h).Magnitude;
            error += weight * e * e;
            intended += weight * r * r;
        }
        if (intended < 1e-15) throw new InvalidOperationException("Degenerate reference");
        return 10 * Math.Log10(Math.Max(error, 1e-30) / intended);
    }

    private static double Bessel(int order, double x)
    {
        double term = 1;
        for (int k = 1; k <= order; ++k) term *= (x * 0.5) / k;
        double result = term;
        for (int k = 1; k <= 24; ++k)
        {
            term *= -(x * x * 0.25) / (k * (k + order));
            result += term;
        }
        return result;
    }

    public static string[] Run()
    {
        var rows = new System.Collections.Generic.List<string>();
        rows.Add("fixture,rate_hz,carrier_hz,modulator_hz,depth_rad,max_unwrapped_frequency_hz,base_residual_dbc,ideal_2x_dbc,ideal_4x_dbc,reference_16x_vs_32x_dbc");
        foreach (double rate in new[] {44100.0,48000.0,96000.0,192000.0})
        {
            foreach (var setting in new[] {new[] {37, 13}, new[] {1200, 256}, new[] {170, 426}})
            {
                foreach (double depth in new[] {0.0, 0.5, 1.0, 2.0})
                {
                    int a = setting[0], b = setting[1];
                    double fa = a * rate / Frames, fb = b * rate / Frames;
                    Complex[] r = Spectrum(a, b, depth, 16, false);
                    Complex[] r32 = Spectrum(a, b, depth, 32, false);
                    rows.Add(string.Format(CultureInfo.InvariantCulture,
                        "PM-sine,{0},{1:F6},{2:F6},{3:F2},{4:F6},{5:F3},{6:F3},{7:F3},{8:F3}",
                        rate, fa, fb, depth, fa + fb * depth, Residual(Spectrum(a,b,depth,1,false),r,rate,false),
                        Residual(Spectrum(a,b,depth,2,false),r,rate,false), Residual(Spectrum(a,b,depth,4,false),r,rate,false),
                        Residual(r,r32,rate,false)));
                }
            }
        }
        const double fs = 48000;
        foreach (var pair in new[] { new[] {1200, 256}, new[] {400, 399}, new[] {256, 256} })
        {
            int a = pair[0], b = pair[1];
            Complex[] r = Spectrum(a,b,0,16,true);
            rows.Add(string.Format(CultureInfo.InvariantCulture,
                "Ring-sine-5Hz,{0},{1:F6},{2:F6},0,{3:F6},{4:F3},{5:F3},{6:F3},{7:F3}",
                fs, a*fs/Frames, b*fs/Frames, (a+b)*fs/Frames,
                Residual(Spectrum(a,b,0,1,true),r,fs,true),Residual(Spectrum(a,b,0,2,true),r,fs,true),
                Residual(Spectrum(a,b,0,4,true),r,fs,true),Residual(r,Spectrum(a,b,0,32,true),fs,true)));
        }
        Complex[] analyticCheck = Spectrum(1200,256,2,32,false);
        double errorDb = 20 * Math.Log10(2 * analyticCheck[1200 + 256].Magnitude / Math.Abs(Bessel(1, 2)));
        rows.Add("check,J1 sideband error dB,"+errorDb.ToString("G9", CultureInfo.InvariantCulture));
        return rows.ToArray();
    }
}
