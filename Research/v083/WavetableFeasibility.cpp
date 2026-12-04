#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int frames = 17;
constexpr int harmonics = 128;
constexpr int families = 6;
constexpr std::array<int,15> caps {128,91,64,45,32,23,16,11,8,6,4,3,2,1,0};
constexpr std::array<const char*,families> familyNames {
    "Copper Morph", "Prismatic Steps", "Hollow Glass", "Vowel Current", "Alloy Shimmer", "Cloud Fold"};
using Complex = std::complex<double>;
using Partial = std::array<Complex,harmonics+1>;

float blend(float a, float b, float u) { return a + u*(b-a); }
double smooth(double x) { return x*x*(3-2*x); }

void fft(std::vector<Complex>& buffer)
{
    const auto n=buffer.size();
    for (size_t i=1,j=0; i<n; ++i)
    {
        size_t bit=n/2;
        for (;j&bit;bit/=2) j^=bit;
        j^=bit;
        if(i<j) std::swap(buffer[i],buffer[j]);
    }
    for(size_t width=2;width<=n;width*=2)
    {
        const auto step=std::polar(1.,2*pi/double(width));
        for(size_t i=0;i<n;i+=width)
        {
            Complex phase=1;
            for(size_t j=0;j<width/2;++j)
            {
                const auto a=buffer[i+j], b=phase*buffer[i+j+width/2];
                buffer[i+j]=a+b;
                buffer[i+j+width/2]=a-b;
                phase*=step;
            }
        }
    }
}

Partial recipe(int family,double position)
{
    Partial result {};
    for(int h=1;h<=harmonics;++h)
    {
        const double k=h;
        double amplitude=0, phase=0;
        switch(family)
        {
            case 0: amplitude=((1-position)+position*(h%2 ? 1.38 : 0))/k; break;
            case 1:
                amplitude=(.16+.84*std::pow(.5+.5*std::cos(k*(.23+.63*position)),3))/std::pow(k,.86);
                phase=.12*std::sin(k*.43)*position;
                break;
            case 2:
                amplitude=(h==1?.65: .42*std::exp(-std::pow((k-2-11*position)/2.7,2)))/std::sqrt(k);
                phase=.3*std::sin(k*.72)*position;
                break;
            case 3:{
                const auto first=std::exp(-std::pow((k-2-7*position)/2.3,2));
                const auto second=std::exp(-std::pow((k-20+9*position)/4.2,2));
                amplitude=(.13+first+.75*second)/std::pow(k,.85);
                break;}
            case 4:
                amplitude=(h==1?.55:(h%3==1?.8:.14)*(.75+.25*std::cos(k*position*.7)))/std::pow(k,.81);
                phase=.53*std::sin(k*.81)*position;
                break;
            case 5:
                amplitude=(h%2?.96:.25)*std::exp(-k/(2+18*position))/std::pow(k,.77);
                phase=.4*std::sin(k*.39)*position;
                break;
        }
        // Fixed fundamental phase aligns the frames without discarding upper-partial phase motion.
        if(h==1) phase=0;
        result[size_t(h)]=std::polar(amplitude,phase-pi/2);
    }
    return result;
}

double taper(int h,int cap)
{
    if(h<=2) return 1;
    if(h>=cap) return 0;
    const auto x=std::clamp((double(h)/cap-.72)/.28,0.,1.);
    return .5+.5*std::cos(pi*x);
}

struct Tier
{
    int length=0;
    std::vector<float> cycles;
};
struct Bank
{
    std::array<std::array<Tier,caps.size()-1>,families> data;
    std::array<std::array<Partial,frames>,families> spectra;
    std::array<double,families> gain {};
    size_t bytes=0;
    explicit Bank(int resolution)
    {
        for(int family=0;family<families;++family)
        {
            for(int frame=0;frame<frames;++frame) spectra[family][frame]=recipe(family,double(frame)/(frames-1));
            double peak=0;
            for(size_t level=0;level+1<caps.size();++level)
            {
                const int cap=caps[level];
                int length=64;
                while(length<cap*(resolution>=2048?16:8) && length<resolution) length*=2;
                auto& tier=data[family][level];
                tier.length=length;
                tier.cycles.resize(size_t(length)*frames);
                bytes+=tier.cycles.capacity()*sizeof(float);
                for(int frame=0;frame<frames;++frame)
                {
                    std::vector<Complex> spectrum(static_cast<size_t>(length));
                    for(int h=1;h<=std::min(cap,length/2-1);++h)
                    {
                        const auto bin=.5*taper(h,cap)*spectra[family][frame][size_t(h)];
                        spectrum[size_t(h)]=bin;
                        spectrum[size_t(length-h)]=std::conj(bin);
                    }
                    fft(spectrum);
                    for(int i=0;i<length;++i)
                    {
                        const auto v=spectrum[size_t(i)].real();
                        peak=std::max(peak,std::abs(v));
                        tier.cycles[size_t(frame*length+i)]=float(v);
                    }
                }
            }
            gain[family]=.90/peak;
            for(auto& tier:data[family])
                for(auto& x:tier.cycles) x*=float(gain[family]);
        }
    }
};

struct PitchPlan { size_t upper=0, lower=0; float mix=0, fade=1; };
PitchPlan plan(double step)
{
    const auto safe=.45/std::max(step,1e-10);
    if(safe<1) return {caps.size()-2,caps.size()-2,0,0};
    for(size_t i=0;i+2<caps.size();++i)
        if(safe>=caps[i])
        {
            const auto top=i==0?caps[0]*1.41421356:double(caps[i-1]);
            const auto mix=std::clamp((safe-caps[i])/(top-caps[i]),0.,1.);
            return {i,i+1,float(smooth(mix)),1};
        }
    return {caps.size()-2,caps.size()-2,0,float(smooth(std::clamp((safe-1)/.15,0.,1.)))};
}

template<bool cubic>
float phaseRead(const float* row,int length,double phase)
{
    const auto location=phase*length;
    const int i=int(location), mask=length-1;
    const float u=float(location-i);
    const float b=row[i&mask], c=row[(i+1)&mask];
    if constexpr(!cubic) return blend(b,c,u);
    else
    {
        const float a=row[(i-1)&mask], d=row[(i+2)&mask];
        return b+.5f*u*(c-a+u*(2*a-5*b+4*c-d+u*(3*(b-c)+d-a)));
    }
}

template<bool cubic>
float tierRead(const Tier& tier,double phase,float position)
{
    const float frame=position*(frames-1);
    const int i=std::min(frames-2,int(frame));
    const auto* data=tier.cycles.data()+size_t(i*tier.length);
    return blend(phaseRead<cubic>(data,tier.length,phase),
                 phaseRead<cubic>(data+tier.length,tier.length,phase),frame-float(i));
}

template<bool cubic>
float sample(const Bank& bank,int family,double phase,float pos,PitchPlan p)
{
    const auto& tiers=bank.data[size_t(family)];
    if(p.fade==0) return 0;
    const auto upper=tierRead<cubic>(tiers[p.upper],phase,pos);
    if(p.upper==p.lower || p.mix>=1) return p.fade*upper;
    const auto lower=tierRead<cubic>(tiers[p.lower],phase,pos);
    return blend(lower,upper,p.mix);
}

double reference(const Bank& bank,int family,double phase,float position,PitchPlan p)
{
    const auto frame=position*(frames-1);
    const int i=std::min(frames-2,int(frame));
    const auto frac=double(frame-i);
    const auto& a=bank.spectra[family][i];
    const auto& b=bank.spectra[family][i+1];
    double value=0;
    for(int h=1;h<=caps[p.upper];++h)
    {
        const auto weight=[&](size_t tier){ return h<=caps[tier]?taper(h,caps[tier]):0.; };
        const auto w=p.upper==p.lower ? weight(p.upper) : (1-p.mix)*weight(p.lower)+p.mix*weight(p.upper);
        const auto c=a[size_t(h)]+(b[size_t(h)]-a[size_t(h)])*frac;
        value+=w*std::real(c*std::polar(1.,2*pi*h*phase));
    }
    return p.fade*bank.gain[family]*value;
}
double db(double a) { return 20*std::log10(std::max(a,1e-16)); }

template<bool cubic>
void accuracy(const Bank& bank,int resolution)
{
    for(int rate : {44100,48000,96000,192000})
        for(int note : {28,60,84,108,120})
        {
            double worstError=-320, worstPeak=0, maximumDc=0;
            const double hz=440*std::exp2((note-69)/12.);
            const auto p=plan(hz/rate);
            for(int family=0;family<families;++family)
                for(float pos : {.00f,.29f,.61f,1.f})
                {
                    double err=0,signal=0,dc=0;
                    constexpr int n=1024;
                    for(int i=0;i<n;++i)
                    {
                        // Offset the probe grid from both table samples and symmetry points.
                        const double phase=(i+.314159)/n;
                        const auto x=sample<cubic>(bank,family,phase,pos,p);
                        const auto ref=reference(bank,family,phase,pos,p);
                        err+=(x-ref)*(x-ref);signal+=ref*ref;dc+=x;
                        worstPeak=std::max(worstPeak,std::abs(double(x)));
                    }
                    worstError=std::max(worstError,db(std::sqrt(err/std::max(signal,1e-15))));
                    maximumDc=std::max(maximumDc,std::abs(dc/n));
                }
            std::cout << "quality," << resolution << ',' << (cubic?"cubic":"linear") << ',' << rate << ','
                      << note << ',' << worstError << ',' << maximumDc << ',' << worstPeak << ',' << bank.bytes << '\n';
        }
}



void stationarySpectrum(const Bank& bank)
{
    constexpr int length=8192;
    for(int rate:{44100,48000,96000,192000})
        for(int note:{28,60,84,108,120})
        {
            const int cycles=std::max(1,int(std::round(440*std::exp2((note-69)/12.)*length/rate)));
            const double step=double(cycles)/length;
            const auto pitch=plan(step);
            double worst=-320,maxFundamentalError=0;
            for(int family=0;family<families;++family)
                for(float pos:{0.f,.42f,1.f})
                {
                    std::vector<Complex> spectrum(size_t(length),Complex{});
                    for(int i=0;i<length;++i)
                        spectrum[size_t(i)]=sample<true>(bank,family,double((i*cycles)%length)/length,pos,pitch);
                    fft(spectrum);
                    double intended=0,other=0;
                    for(int i=1;i<=length/2;++i)
                    {
                        const auto energy=std::norm(spectrum[size_t(i)]);
                        if(i%cycles==0 && i/cycles<=caps[pitch.upper]) intended+=energy;
                        else other+=energy;
                    }
                    const auto frame=pos*(frames-1);
                    const int a=std::min(frames-2,int(frame));
                    const double u=frame-a;
                    const auto first=(1-u)*bank.spectra[family][a][1]+u*bank.spectra[family][a+1][1];
                    const auto wanted=std::abs(first)*bank.gain[family]*pitch.fade;
                    maxFundamentalError=std::max(maxFundamentalError,
                        std::abs(db(2*std::abs(spectrum[size_t(cycles)])/length/std::max(wanted,1e-15))));
                    worst=std::max(worst,db(std::sqrt(other/std::max(intended,1e-15))));
                }
            std::cout<<"spectrum,"<<rate<<','<<note<<','<<step*rate<<','<<worst<<','<<maxFundamentalError<<'\n';
        }
}
void frameAccuracy()
{
    for(int count:{9,17,33})
        for(int family=0;family<families;++family)
        {
            double worst=-320;
            for(int i=1;i<64;++i)
            {
                const double position=(i-.31)/64.;
                const auto frame=position*(count-1);
                const int index=int(frame);
                const auto a=recipe(family,double(index)/(count-1));
                const auto b=recipe(family,double(index+1)/(count-1));
                const auto exact=recipe(family,position);
                double e=0,s=0;
                for(int h=1;h<=harmonics;++h)
                {
                    e+=std::norm(a[h]+(b[h]-a[h])*(frame-index)-exact[h]);
                    s+=std::norm(exact[h]);
                }
                worst=std::max(worst,db(std::sqrt(e/s)));
            }
            std::cout<<"frame-design,"<<count<<','<<family<<','<<worst<<'\n';
        }
}

void motion(const Bank& bank)
{
    for(int rate:{44100,48000,96000,192000})
        for(double movement:{.3,32.,440.})
        {
            double phase=.375, peak=0, energy=0, residual=0, refEnergy=0, maxError=0;
            const int count=rate/4;
            for(int i=0;i<count;++i)
            {
                const double t=double(i)/rate;
                const double pitch=(440+240*std::sin(2*pi*3*t))/rate;
                const auto p=plan(pitch);
                const float pos=float(.5+.49*std::sin(2*pi*movement*t));
                const auto fade=float(smooth(std::clamp((t-.105)/.012,0.,1.)));
                const auto actual=blend(sample<true>(bank,1,phase,pos,p),sample<true>(bank,4,phase,pos,p),fade);
                const auto ref=reference(bank,1,phase,pos,p)*(1-fade)+reference(bank,4,phase,pos,p)*fade;
                peak=std::max(peak,std::abs(double(actual)));
                energy+=actual*actual;
                residual+=(actual-ref)*(actual-ref);
                refEnergy+=ref*ref;
                maxError=std::max(maxError,std::abs(actual-ref));
                phase+=pitch;
                if(phase>=1) phase-=1;
            }
            std::cout << "motion," << rate << ',' << movement << ',' << db(std::sqrt(residual/refEnergy)) << ','
                      << peak << ',' << std::sqrt(energy/count) << ','<<maxError<<'\n';
        }

    double jump=0;
    for(auto cap:caps)
        if(cap>0)
            for(int i=0;i<257;++i)
            {
                const double phase=double(i)/257;
                const auto a=sample<true>(bank,0,phase,.42f,plan(.45/(cap+1e-6)));
                const auto b=sample<true>(bank,0,phase,.42f,plan(.45/(cap-1e-6)));
                jump=std::max(jump,double(std::abs(a-b)));
            }
    std::cout<<"mip-boundary,"<<jump<<'\n';
    if(jump>3e-5) throw std::runtime_error("Mipmap transition discontinuity");
}

struct Lane { double phase=0, step=0; float left=0,right=0; PitchPlan pitch; };
struct Instance
{
    std::array<Lane,64> lanes;
    std::uint64_t frame=0;
    explicit Instance(int rate)
    {
        constexpr std::array<int,8> notes {43,48,55,59,62,64,67,72};
        for(size_t i=0;i<lanes.size();++i)
        {
            const auto voice=i/8, oscillator=i/4%2, unison=i%4;
            const auto pitch=notes[voice]+(oscillator?12:0);
            auto& lane=lanes[i];
            lane.phase=std::fmod(double(i)*.61803398875,1.);
            lane.step=440*std::exp2((double(pitch)-69+(double(unison)-1.5)*.12)/12)/rate;
            lane.pitch=plan(lane.step*1.01);
            const auto pan=float(unison)/3;
            lane.left=(.82f-.55f*pan)*.018f;
            lane.right=(.27f+.55f*pan)*.018f;
        }
    }
    template<bool cubic>
    float render(const Bank& bank,int length,int mode)
    {
        float total=0;
        const bool switching=mode==2;
        const float step=.00137f;
        for(int i=0;i<length;++i)
        {
            const auto at=static_cast<float>((frame+std::uint64_t(i))%16384);
            const auto ramp=1-std::abs(at/8192-1);
            const float pitch=1+step*(2*ramp-1);
            float left=0,right=0;
            for(size_t j=0;j<lanes.size();++j)
            {
                auto& lane=lanes[j];
                const auto family=j/4%2==0?1:4;
                const float pos=j/4%2==0?ramp:1-ramp;
                auto value=sample<cubic>(bank,family,lane.phase,pos,lane.pitch);
                if(switching)
                    value=blend(value,sample<cubic>(bank,family+1,lane.phase,pos,lane.pitch),ramp);
                left+=lane.left*value;right+=lane.right*value;
                lane.phase+=lane.step*pitch;
                if(lane.phase>=1) lane.phase-=1;
            }
            total+=.46f*left+.54f*right;
        }
        frame+=std::uint64_t(length);
        return total;
    }
};

template<bool cubic>
void benchmark(const Bank& bank,int rate,int length,int count,int mode)
{
    using Clock=std::chrono::steady_clock;
    std::array<Instance,3> instances {Instance(rate),Instance(rate),Instance(rate)};
    const auto callbacks=rate==192000?5000:3000;
    std::vector<double> timings, groups;
    timings.reserve(size_t(callbacks*count));groups.reserve(size_t(callbacks));
    float checksum=0;
    for(int b=-80;b<callbacks;++b)
    {
        const auto group=Clock::now();
        for(int n=0;n<count;++n)
        {
            const auto start=Clock::now();
            checksum+=instances[n].render<cubic>(bank,length,mode);
            const auto stop=Clock::now();
            if(b>=0) timings.push_back(std::chrono::duration<double,std::micro>(stop-start).count());
        }
        if(b>=0) groups.push_back(std::chrono::duration<double,std::micro>(Clock::now()-group).count());
    }
    const auto print=[&](std::vector<double>& v,const char* scope){
        std::sort(v.begin(),v.end());
        const auto deadline=1e6*length/rate;
        std::cout<<"timing,"<<(cubic?"cubic":"linear")<<','<<scope<<','<<rate<<','<<length<<','<<count<<','<<mode
                 <<','<<v[v.size()/2]<<','<<v[v.size()*95/100]<<','<<v[v.size()*99/100]<<','<<v.back()
                 <<','<<(v.end()-std::upper_bound(v.begin(),v.end(),deadline))<<','<<v.size()<<','<<checksum<<'\n';
    };
    print(timings,"callback");
    if(count>1) print(groups,"serial-group");
}

void writeWave(const std::filesystem::path& path,const std::vector<std::int16_t>& audio)
{
    std::ofstream file(path,std::ios::binary);
    const auto put=[&](auto value){file.write(reinterpret_cast<const char*>(&value),sizeof(value));};
    const auto bytes=std::uint32_t(audio.size()*sizeof(audio[0]));
    file.write("RIFF",4);put(std::uint32_t(36+bytes));file.write("WAVEfmt ",8);
    put(std::uint32_t(16));put(std::uint16_t(1));put(std::uint16_t(2));put(std::uint32_t(48000));
    put(std::uint32_t(192000));put(std::uint16_t(4));put(std::uint16_t(16));
    file.write("data",4);put(bytes);file.write(reinterpret_cast<const char*>(audio.data()),bytes);
    if(!file) throw std::runtime_error("WAV export failed");
}


void oversampledMotion(const Bank& bank)
{
    constexpr int factor=4, radius=128, points=4096;
    std::array<double,2*radius+1> fir {};
    double total=0;
    for(int tap=-radius;tap<=radius;++tap)
    {
        const double x=double(tap)/radius;
        const auto window=.42+.5*std::cos(pi*x)+.08*std::cos(2*pi*x);
        constexpr double cutoff=.485/factor;
        const auto weight=window*(tap==0?2*cutoff:std::sin(2*pi*cutoff*tap)/(pi*tap));
        fir[size_t(tap+radius)]=weight;
        total+=weight;
    }
    for(auto& weight:fir) weight/=total;
    for(int rate:{44100,48000,96000,192000})
        for(double speed:{32.,440.})
        {
            const double hz=.088*rate; // Stress a pitch tier near its harmonic budget.
            const auto pitch=plan(hz/rate);
            const auto probe=[&](double t){
                return float(.5+.49*std::sin(2*pi*speed*t));
            };
            const auto phase=[&](double t){
                const auto cycle=hz*t+.25;
                return cycle-std::floor(cycle);
            };
            std::vector<double> y(size_t(points*factor+2*radius));
            for(size_t i=0;i<y.size();++i)
            {
                const double t=(double(i)-radius)/(rate*factor);
                y[i]=reference(bank,1,phase(t),probe(t),pitch);
            }
            double residual=0,energy=0;
            for(int i=0;i<points;++i)
            {
                double ref=0;
                for(size_t j=0;j<fir.size();++j) ref+=fir[j]*y[size_t(i*factor)+j];
                const double t=double(i)/rate;
                const auto actual=sample<true>(bank,1,phase(t),probe(t),pitch);
                residual+=(actual-ref)*(actual-ref);
                energy+=ref*ref;
            }
            std::cout<<"oversampled-motion,"<<rate<<','<<speed<<','<<db(std::sqrt(residual/energy))<<'\n';
        }
}
void audition(const Bank& bank,const std::filesystem::path& folder)
{
    std::filesystem::create_directories(folder);
    std::ofstream samples(folder/"frames.csv");
    for(int f=0;f<families;++f)
        for(int row=0;row<frames;++row)
            for(int i=0;i<161;++i)
                samples << f << ',' << row << ',' << i << ',' << sample<true>(bank,f,double(i)/160,float(row)/16,plan(130.8/48000)) << '\n';
    const std::array<const char*,5> fileNames {"static-positions","slow-morph","fast-modulation","chords","stereo-unison"};
    for(int f=0;f<families;++f)
        for(int mode=0;mode<5;++mode)
        {
            std::vector<std::int16_t> output;
            std::array<double,8> phases {};
            const int voices=mode==4?4:mode==3?4:1;
            constexpr int count=48000*3, notes[] {48,55,60,64};
            for(int i=0;i<count;++i)
            {
                const double t=double(i)/48000;
                const float pos=mode==0?float(i/48000)*.5f:
                    float(.5+.49*std::sin(2*pi*(mode==2?24:.27)*t));
                const float envelope=float(std::min({1.,t*50,(3.-t)*10,
                    mode==0?double(std::min(i%48000,48000-i%48000))/300:1.}));
                std::array<float,2> mix {};
                for(int v=0;v<voices;++v)
                {
                    const double cents=mode==4?double(v)*.13-.195:0;
                    const double inc=440*std::exp2(((mode==3?notes[v]:48)-69+cents)/12.)/48000;
                    const auto value=sample<true>(bank,f,phases[v],pos,plan(inc))*envelope*.35f/float(voices);
                    const float pan=mode==4?float(v)/3:.5f;
                    mix[0]+=value*(1.4f-.8f*pan);mix[1]+=value*(.6f+.8f*pan);
                    phases[v]+=inc;
                    if(phases[v]>=1) phases[v]-=1;
                }
                for(float ch:mix) output.push_back(static_cast<std::int16_t>(std::clamp(ch,-1.f,1.f)*32767));
            }
            writeWave(folder/(std::string(familyNames[f])+" - "+fileNames[mode]+".wav"),output);
        }
}
}

int main(int argc,char* argv[])
{
    try
    {
        if(argc!=2) throw std::runtime_error("Usage: WavetableFeasibility output-directory");
        for(int resolution:{256,512,1024,2048})
        {
            Bank bank(resolution);
            accuracy<false>(bank,resolution);
            accuracy<true>(bank,resolution);
        }
        Bank selected(2048);
        stationarySpectrum(selected);
        frameAccuracy();
        motion(selected);
        oversampledMotion(selected);
        for(const auto& workload : {std::array<int,3>{44100,256,1},{44100,256,3},{48000,64,1},{48000,97,1},
                                    {96000,64,1},{192000,32,1}})
        {
            benchmark<false>(selected,workload[0],workload[1],workload[2],1);
            benchmark<true>(selected,workload[0],workload[1],workload[2],1);
            benchmark<true>(selected,workload[0],workload[1],workload[2],2);
        }
        audition(selected,argv[1]);
        std::cout<<"PASS: isolated wavetable feasibility\n";
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
