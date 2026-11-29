using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Numerics;

public static class PM2xQualification
{
    private const int N = 1024, Size = 2048;
    private const double Tau = 2 * Math.PI;
    private static readonly string[] Names = {"Sine","Saw","Square","Triangle","Pulse","Folded Sine","Additive Organ"};
    private static readonly double[] Fir = MakeFir();
    private static readonly Dictionary<(int,int,int),double[]> Tables = new();

    private static double I0(double x)
    {
        double sum = 1, term = 1;
        for (int k = 1; k <= 26; k++) { term *= x*x/(4*k*k); sum += term; }
        return sum;
    }

    private static double[] MakeFir()
    {
        var h = new double[129];
        const double beta = 8.6;
        for (int i=0; i<h.Length; i++)
        {
            int n = i-64;
            if (n==0) h[i]=0.5;
            else if ((n&1)!=0)
                h[i]=Math.Sin(Math.PI*n/2)/(Math.PI*n)*I0(beta*Math.Sqrt(1-n*n/4096.0))/I0(beta);
        }
        double odd=0;
        for (int i=1;i<h.Length;i+=2) odd+=h[i];
        for (int i=1;i<h.Length;i+=2) h[i]*=0.5/odd;
        return h;
    }

    public sealed class Decimator
    {
        private readonly double[] history = new double[256];
        private int pos = 0;
        private void Push(double input) { pos=(pos+1)&255; history[pos]=input; }
        public double Next(double even, double odd)
        {
            Push(even);
            double result=0.5*history[(pos-64)&255];
            for (int k=1;k<64;k+=2)
                result+=Fir[k]*(history[(pos-k)&255]+history[(pos-128+k)&255]);
            Push(odd);
            return result;
        }
    }

    private static void FFT(Complex[] a,bool inverse=false)
    {
        for(int i=1,j=0;i<a.Length;i++)
        {
            int bit=a.Length>>1;
            for(;(j&bit)!=0;bit>>=1) j^=bit;
            j^=bit;
            if(i<j) (a[i],a[j])=(a[j],a[i]);
        }
        for(int width=2;width<=a.Length;width<<=1)
        {
            Complex step=Complex.FromPolarCoordinates(1,(inverse?Tau:-Tau)/width);
            for(int left=0;left<a.Length;left+=width)
            {
                Complex w=1;
                for(int k=0;k<width/2;k++,w*=step)
                {
                    int i=left+k,j=i+width/2;
                    Complex v=w*a[j], u=a[i];
                    a[i]=u+v; a[j]=u-v;
                }
            }
        }
        if(inverse) for(int i=0;i<a.Length;i++) a[i]/=a.Length;
    }

    private static double Response(double f)
    {
        double value=0.5;
        for(int k=1;k<64;k+=2) value+=2*Fir[k]*Math.Cos(Math.PI*f*(64-k));
        return value;
    }

    private static double Raw(int wave,double p,int shape)
    {
        double s=Math.Sin(Tau*p);
        switch(wave)
        {
            case 0:return s;
            case 1:return (2*p-1)*0.75;
            case 2:return p<0.5?0.75:-0.75;
            case 3:return 1-4*Math.Abs(p-0.5);
            case 4:
                double duty=shape==0?0.05:shape==1?0.95:0.5;
                return 0.75*((p<duty?1:0)-duty);
            case 5:
                double x=s*(shape==0?1:4);
                double offset=x+1; return 1-Math.Abs(offset-4*Math.Floor(offset*0.25)-2);
            default:
                double[] weights=shape==0?new[]{1.0,0.40,0.22,0.10,0.04,0.025}:new[]{1.0,0.18,0.55,0.32,0.28,0.22};
                double sum=0;
                for(int k=0;k<6;k++) sum+=weights[k]*Math.Sin(Tau*p*new[]{1,2,3,4,6,8}[k]);
                return sum/2.55;
        }
    }

    private static double[] Table(int wave,int shape,int max)
    {
        max=Math.Min(max,Size/4);
        var key=(wave,shape,max);
        if(Tables.TryGetValue(key,out double[] found)) return found;
        var bins=new Complex[Size];
        for(int i=0;i<Size;i++) bins[i]=Raw(wave,(i+0.5)/Size,shape);
        FFT(bins);
        bins[0]=0;
        for(int i=1;i<=Size/2;i++)
        {
            double taper=i>max?0:Math.Clamp((max+1-i)/2.0,0,1);
            if(wave==0 && i==1 && max>=1) taper=1;
            bins[i]*=Complex.FromPolarCoordinates(taper,-Math.PI*i/Size);
            if(i<Size/2) bins[Size-i]=Complex.Conjugate(bins[i]);
        }
        FFT(bins,true);
        var table=new double[Size];
        for(int i=0;i<Size;i++) table[i]=bins[i].Real;
        Tables[key]=table;
        return table;
    }

    private static double Eval(double[] t,double phase)
    {
        double index=(phase-Math.Floor(phase))*Size;
        int i=(int)index;
        double a=t[i&(Size-1)];
        return a+(index-i)*(t[(i+1)&(Size-1)]-a);
    }

    private sealed class Voice
    {
        private readonly double[] a,b,nextA,nextB,rampA,rampB;
        private readonly int waveA,waveB,aBin,bBin;
        private readonly bool stress,ring;
        private readonly double depth;
        public Voice(int aw,int bw,int fa,int fb,int shape,double d,bool changing,bool ringMode)
        {
            waveA=aw; waveB=bw; aBin=fa; bBin=fb; stress=changing; depth=d; ring=ringMode;
            double cap=ring?0.45*N/(fa+fb):0;
            int aLimit=(int)(ring?cap:0.45*N/fa), bLimit=(int)(ring?cap:0.45*N/fb);
            a=Table(aw,shape,aLimit); b=Table(bw,shape,bLimit);
            nextA=Table((aw+1)%7,1-shape,aLimit); nextB=Table((bw+1)%7,1-shape,bLimit);
            rampA=Table(1,0,aLimit); rampB=Table(1,0,bLimit);
        }

        public (double,double) At(double t, int layers=1)
        {
            double fade=stress?0.5-0.5*Math.Cos(Tau*t):0;
            double bPhase=bBin*t;
            // Difference of the same bandlimited saw at two phases supports moving Pulse edges.
            double source=waveB==0?Math.Sin(Tau*bPhase):Eval(b,bPhase);
            if(stress)
            {
                if(waveB==4)
                {
                    var ramp=rampB;
                    source=0.5*(Eval(ramp,bPhase)-Eval(ramp,bPhase-(0.5+0.45*Math.Sin(Tau*t))));
                }
                else source=(1-fade)*source+fade*Eval(nextB,bPhase);
            }
            double modulation=depth*(stress?(0.5+0.5*Math.Cos(2*Tau*t)):1)*source/Tau;
            double left=0,right=0;
            for(int i=0;i<layers;i++)
            {
                double position=layers==1?0:(2.0*i/(layers-1)-1);
                double p=(aBin+(stress&&layers>1?2*i-layers+1:0))*t+i/(double)layers;
                double lookup=p+(ring?0:modulation);
                double y=waveA==0?Math.Sin(Tau*lookup):Eval(a,lookup);
                if(stress)
                {
                    if(waveA==4)
                    {
                        var ramp=rampA;
                        y=0.5*(Eval(ramp,lookup)-Eval(ramp,lookup-(0.5+0.45*Math.Cos(Tau*t))));
                    }
                    else y=(1-fade)*y+fade*Eval(nextA,lookup);
                }
                if(ring) y*=source;
                double contribution=layers==1?1:((1+position)*fade*0.3+(1-fade*0.3))/layers;
                left+=y*contribution*Math.Sqrt(1-position*0.8);
                right+=y*contribution*Math.Sqrt(1+position*0.8);
            }
            return (left,right);
        }
    }

    private static double Db(double v) => 10*Math.Log10(Math.Max(v,1e-30));
    private static (double,double,double) Compare(Voice v,int refFactor,int layers,bool ring,double rate)
    {
        var referenceL=new Complex[N*refFactor];
        var referenceR=new Complex[N*refFactor];
        for(int i=0;i<referenceL.Length;i++)
        {
            var frame=v.At(i/(double)referenceL.Length,layers);
            referenceL[i]=frame.Item1;
            referenceR[i]=frame.Item2;
        }
        FFT(referenceL); FFT(referenceR);
        var left=new Complex[N]; var right=new Complex[N];
        var dl=new Decimator(); var dr=new Decimator();
        double pole=Math.Exp(-Tau*5/rate), lastL=0,lastR=0, dcL=0,dcR=0;
        if(ring)
        {
            var last=v.At(-1.0/N,layers);
            lastL=last.Item1; lastR=last.Item2;
            for(int i=0;i<N;i++)
            {
                var sample=v.At(i/(double)N,layers);
                dcL=sample.Item1-lastL+pole*dcL; lastL=sample.Item1;
                dcR=sample.Item2-lastR+pole*dcR; lastR=sample.Item2;
            }
            double denominator=1-Math.Pow(pole,N);
            dcL/=denominator; dcR/=denominator;
        }
        for(int i=ring?0:-96;i<N+32;i++)
        {
            var even=v.At(i/(double)N,layers);
            var odd=ring?(0.0,0.0):v.At((i+0.5)/N,layers);
            double l=ring?even.Item1:dl.Next(even.Item1,odd.Item1);
            double r=ring?even.Item2:dr.Next(even.Item2,odd.Item2);
            int j=i-(ring?0:32);
            if(ring)
            {
                dcL=l-lastL+pole*dcL; lastL=l; l=dcL;
                dcR=r-lastR+pole*dcR; lastR=r; r=dcR;
            }
            if(j>=0&&j<N){left[j]=l;right[j]=r;}
        }
        FFT(left); FFT(right);
        double power=0, error=0, intent=0, rawError=0;
        for(int i=0;i<N/2;i++)
        {
            double weight=i==0?1:2;
            Complex z=Complex.FromPolarCoordinates(1,-Tau*i/N);
            Complex h=ring?(1-z)/(1-pole*z):Response(i/(double)N);
            var al=referenceL[i]/refFactor; var ar=referenceR[i]/refFactor;
            double raw=(al.Magnitude*al.Magnitude+ar.Magnitude*ar.Magnitude)*weight;
            if(ring) raw*=h.Magnitude*h.Magnitude;
            power+=raw;
            intent+=raw*(ring?1:h.Magnitude*h.Magnitude);
            var el=left[i]-h*al; var er=right[i]-h*ar;
            error+=weight*(el.Magnitude*el.Magnitude+er.Magnitude*er.Magnitude);
            var ul=left[i]-(ring?h*al:al);var ur=right[i]-(ring?h*ar:ar);
            rawError+=weight*(ul.Magnitude*ul.Magnitude+ur.Magnitude*ur.Magnitude);
        }
        if(power/N/N < 1e-14 || intent/N/N < 1e-14) return (double.NaN,double.NaN,double.NaN);
        return (Db(error/intent),Db(intent/power),Db(rawError/power));
    }

    public static string[] Spectrum()
    {
        var rows=new List<string>{"mode,scenario,rate_hz,a_hz,b_hz,carrier,modulator,shape_profile,depth_rad,a_layers,ref_factor,filter_matched_residual_dbc,intended_power_change_db,uncompensated_residual_dbc,gate_dbc,status"};
        foreach(int rate in new[]{44100,48000,96000,192000})
        for(int a=0;a<7;a++) for(int b=0;b<7;b++)
        {
            foreach(var fixture in new[]{("low",5,3,0,1.0,1),("mid",47,13,1,2.0,1),("high",300,64,1,2.0,1),
                                          ("zero",300,64,0,0.0,1),("stress",129,93,0,2.0,4),("reverse",42,106,1,2.0,1)})
            {
                var (name,fa,fb,shape,depth,layers)=fixture;
                bool moving=name=="stress";
                var result=Compare(new Voice(a,b,fa,fb,shape,depth,moving,false),16,layers,false,rate);
                double gate=moving?-35:-45;
                rows.Add(FormattableString.Invariant($"PM,{name},{rate},{fa*(double)rate/N:F6},{fb*(double)rate/N:F6},{Names[a]},{Names[b]},{shape},{depth:F2},{layers},16,{result.Item1:F4},{result.Item2:F4},{result.Item3:F4},{gate},{Status(result.Item1,gate)}"));
            }
            foreach (var (name,fa,fb,shape) in new[]{("mid",47,13,0),("high",300,64,1)})
            {
                var result=Compare(new Voice(a,b,fa,fb,shape,0,false,true),16,1,true,rate);
                rows.Add(FormattableString.Invariant($"Ring,{name},{rate},{fa*(double)rate/N:F6},{fb*(double)rate/N:F6},{Names[a]},{Names[b]},{shape},0,1,16,{result.Item1:F4},{result.Item2:F4},{result.Item3:F4},-45,{Status(result.Item1,-45)}"));
            }
        }
        foreach(var entry in new[]{("original",0,0,300,64,1,false,1),("high-converge",2,2,300,64,1,false,1),
                                    ("stress-converge",4,4,129,93,0,true,4),("reverse-converge",0,0,42,106,1,false,1),("worst-converge",5,2,42,106,1,false,1)})
        {
            var (name,a,b,fa,fb,shape,moving,layers)=entry;
            var v=new Voice(a,b,fa,fb,shape,2,moving,false);
            foreach(int factor in new[]{16,32})
            {
                var r=Compare(v,factor,layers,false,48000);
                var gate=moving?-35:-45;
                rows.Add(FormattableString.Invariant($"PM,{name},48000,{fa*48000.0/N:F6},{fb*48000.0/N:F6},{Names[a]},{Names[b]},{shape},2,{layers},{factor},{r.Item1:F4},{r.Item2:F4},{r.Item3:F4},{gate},{Status(r.Item1,gate)}"));
            }
        }
        return rows.ToArray();
    }

    private static string Status(double result,double gate)=>double.IsNaN(result)?"degenerate":result<gate?"pass":"fail";

    public static string[] Filter()
    {
        var text=new List<string>();
        double passMin=1,passMax=0,stop=0;
        for(int i=0;i<=10000;i++)
        {
            double f=i/10000.0, a=Math.Abs(Response(f));
            if(f<=0.45){passMin=Math.Min(passMin,a);passMax=Math.Max(passMax,a);}
            if(f>=0.55) stop=Math.Max(stop,a);
        }
        text.Add(FormattableString.Invariant($"Passband [0,.45 Fs]: {20*Math.Log10(passMin):F6} to {20*Math.Log10(passMax):F6} dB"));
        text.Add(FormattableString.Invariant($"Stopband [.55 Fs,Fs]: {20*Math.Log10(stop):F3} dB maximum"));
        foreach(double f in new[]{0.45,0.46,0.47,0.48,0.49,0.50,0.55,26062.5/48000})
            text.Add(FormattableString.Invariant($"Response {f:F7} Fs: {20*Math.Log10(Math.Abs(Response(f))):F3} dB"));
        var dec=new Decimator();
        double peak=0;int index=-1;
        for(int i=0;i<130;i++)
        {
            double y=dec.Next(i==0?1:0,0);
            if(Math.Abs(y)>peak) {peak=Math.Abs(y); index=i;}
        }
        text.Add($"Even-input impulse peak: base sample {index}, value {peak}");
        // Two equally weighted coherent copies: compare the unaligned dry mix to known delay alignment.
        const double tone=750;
        double unaligned=(0.5+0.5*Response(tone/48000)*Complex.FromPolarCoordinates(1,-Tau*tone*32/48000)).Magnitude;
        double aligned=Math.Abs(0.5+0.5*Response(tone/48000));
        text.Add(FormattableString.Invariant($"48 kHz, 750 Hz matched dry/wet tone, 50%: no dry delay {20*Math.Log10(unaligned):F3} dB, aligned {20*Math.Log10(aligned):F6} dB"));
        return text.ToArray();
    }


    public static string[] Alignment()
    {
        var results=new List<string>();
        const int d=32;
        const int count=4096;
        var wet=new Decimator();
        double aligned=0,reverse=0,expected=0;
        double Tone(double t)=>Math.Sin(Tau*750*t/48000.0);
        for(int i=-128;i<count;i++)
        {
            double delayed=wet.Next(Tone(i),Tone(i+0.5));
            if(i<0) continue;
            var a=0.5*(Tone(i-d)+delayed);
            var u=0.5*(Tone(i)+delayed);
            aligned+=a*a; reverse+=u*u; expected+=Tone(i-d)*Tone(i-d);
        }
        results.Add(FormattableString.Invariant($"Streaming 50% dry/wet at 750 Hz: aligned {Db(aligned/expected):F6} dB, undelayed dry {Db(reverse/expected):F3} dB"));
        double linearMax=0;
        var summed=new Decimator[2]{new Decimator(),new Decimator()};
        var isolated=new Decimator[2,5];
        for(int j=0;j<2;j++)for(int i=0;i<5;i++) isolated[j,i]=new Decimator();
        for(int n=0;n<2048;n++)
        {
            for(int c=0;c<2;c++)
            {
                double even=0,odd=0,split=0;
                for(int lane=0;lane<5;lane++)
                {
                    double position=lane==4?0:(2.0*lane/3-1);
                    double pan=Math.Sqrt(1+(c==0?-1:1)*position*0.8);
                    // Fifth lane is the primary anchor. A lane fades during the fixture.
                    double weight=(lane==4?0.2:0.2*(lane==3?Math.Clamp((950.0-n)/256,0,1):1))*pan;
                    double x=weight*Math.Sin(Tau*(0.06+0.001*lane)*n);
                    double y=weight*Math.Sin(Tau*(0.06+0.001*lane)*(n+0.5));
                    even+=x;odd+=y;
                    split+=isolated[c,lane].Next(x,y);
                }
                linearMax=Math.Max(linearMax,Math.Abs(summed[c].Next(even,odd)-split));
            }
        }
        results.Add(FormattableString.Invariant($"Stereo sum-before-decimate versus five filtered lanes with primary/fade: peak delta {linearMax:G9} FS"));
        var cold=new Decimator();
        double first=cold.Next(1,1),atFull=0;
        for(int i=1;i<100;i++)
        {
            double y=cold.Next(1,1);
            if(i==64) atFull=y;
        }
        results.Add(FormattableString.Invariant($"Cold activation at unity input: first even output {first:G9}, at sample 64 {atFull:G9}"));

        var analytic=new Decimator();
        Complex component=0;
        for(int i=-96;i<N+32;i++)
        {
            double Evaluate(double p)=>Math.Sin(Tau*300*p/N+2*Math.Sin(Tau*64*p/N));
            double y=analytic.Next(Evaluate(i),Evaluate(i+0.5));
            if(i>=32) component+=y*Complex.FromPolarCoordinates(1,-Tau*364*(i-32)/N);
        }
        const double j1=0.5767248077568734;
        double measured=2*component.Magnitude/N;
        double expectedJ=j1*Math.Abs(Response(364.0/N));
        results.Add(FormattableString.Invariant($"Original-fixture J1 sideband: measured {measured:F9}, expected {expectedJ:F9}, delta {20*Math.Log10(measured/expectedJ):F6} dB"));
        results.Add("No timing/latency changes to the accepted plug-in. This fixture does not model host PDC.");
        return results.ToArray();
    }
    public static string[] Timing()
    {
        var csv=new List<string>{"rate_hz,block,instances,layers,callbacks,individual_median_us,individual_p95_us,individual_p99_us,individual_max_us,individual_deadline_misses,serial_median_us,serial_p95_us,serial_p99_us,serial_max_us,serial_deadline_misses"};
        double checksum=0;
        foreach(int rate in new[]{44100,48000,96000,192000})
        foreach(int block in new[]{32,64,97,256})
        foreach(int layers in new[]{1,2,4})
        foreach(int instances in new[]{1,3})
        {
            if(block==256 && rate!=44100) continue;
            var voices=new Voice[instances,8];
            var filters=new Decimator[instances,8,2];
            for(int i=0;i<instances;i++)for(int j=0;j<8;j++)
            {
                voices[i,j]=new Voice(1,4,47+j,13+j,0,2,false,false);
                filters[i,j,0]=new Decimator(); filters[i,j,1]=new Decimator();
            }
            int repeats=rate==192000&&block==32&&instances==1&&layers==4?100000:450;
            var times=new double[repeats*instances];var groups=new double[repeats];
            double convert=1e6/Stopwatch.Frequency;
            for(int repeat=-20;repeat<repeats;repeat++)
            {
                long groupStart=Stopwatch.GetTimestamp();
                for(int i=0;i<instances;i++)
                {
                    long start=Stopwatch.GetTimestamp();
                    for(int s=0;s<block;s++)
                    {
                        double time=((repeat*block+s)&1023)/(double)N;
                        for(int j=0;j<8;j++)
                        {
                            var even=voices[i,j].At(time,layers);
                            var odd=voices[i,j].At(time+0.5/N,layers);
                            checksum+=filters[i,j,0].Next(even.Item1,odd.Item1)+filters[i,j,1].Next(even.Item2,odd.Item2);
                        }
                    }
                    if(repeat>=0) times[repeat*instances+i]=(Stopwatch.GetTimestamp()-start)*convert;
                }
                if(repeat>=0) groups[repeat]=(Stopwatch.GetTimestamp()-groupStart)*convert;
            }
            double budget=block*1e6/rate;
            Array.Sort(times);Array.Sort(groups);
            csv.Add(FormattableString.Invariant($"{rate},{block},{instances},{layers},{times.Length},{Summary(times,budget)},{Summary(groups,budget)}"));
        }
        GC.KeepAlive(checksum); return csv.ToArray();
    }

    private static string Summary(double[] v,double budget)
    {
        int misses=0;foreach(double t in v) if(t>budget) misses++;
        return FormattableString.Invariant($"{v[v.Length/2]:F3},{v[(int)(0.95*v.Length)]:F3},{v[(int)(0.99*v.Length)]:F3},{v[^1]:F3},{misses}");
    }
}
