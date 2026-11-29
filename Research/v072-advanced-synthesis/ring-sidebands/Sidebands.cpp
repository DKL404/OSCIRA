#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string_view>
#include <vector>
using C=std::complex<double>;
constexpr double tau=2*std::numbers::pi;
constexpr int N=4096, limit=8, refLimit=64;
enum Wave { sine,saw,square,pulse,fold,organ,tri };
using Coeff=std::array<C,refLimit+1>;
const auto foldCoeffs=[]{
    Coeff out{};
    for(int i=0;i<4096;++i){
        const double phase=double(i)/4096, x=4*std::sin(tau*phase)+1;
        const double y=1-std::abs(x-4*std::floor(x/4)-2);
        auto z=std::polar(1.,-tau*phase); C w=z;
        for(int n=1;n<=refLimit;++n,w*=z) out[n]+=y*w/4096.;
    }
    return out;
}();
double gain(double f,double lo,double hi) {
    auto x=std::clamp((hi-std::abs(f))/(hi-lo),0.,1.);return x*x*(3-2*x);
}
C coeff(Wave wave,int n,double duty) {
    const double pi=std::numbers::pi;
    switch(wave){
        case sine: return n==1?C{0,-.5}:C{};
        case saw: return C{0,1./(pi*n)};
        case square:return n%2?C{0,-2./(pi*n)}:C{};
        case pulse:return (1.-std::polar(1.,-tau*n*duty))/C{0,tau*n*std::max(duty,1-duty)};
        case fold:return foldCoeffs[n];
        case tri:return n%2?C{-4./(pi*pi*n*n),0}:C{};
        case organ:{
            constexpr int partials[]{1,2,3,4,6,8};constexpr double amps[]{1,.18,.55,.32,.28,.22};
            for(int j=0;j<6;++j)if(n==partials[j])return C{0,-amps[j]/5.10};
            return {};
        }
    }
    return {};
}
struct Phase { double a,b,da,db,width,blend; };
Phase phaseAt(double frame,int a,int b,bool dynamic) {
    auto t=frame/N, w=tau*t;
    auto pa=[a,dynamic](double x){return a*x+(dynamic?2.2*std::sin(tau*9*x):0.);};
    auto pb=[b,dynamic](double x){return b*x+(dynamic?1.4*std::sin(tau*7*x):0.);};
    return {pa(t),pb(t),pa(t+.5/N)-pa(t-.5/N),pb(t+.5/N)-pb(t-.5/N),
        dynamic?.5+.45*std::sin(3*w):.19,dynamic?.5-.5*std::cos(w):0.};
}
struct Partials{
    std::array<C,refLimit+1> v{};
    int count=0;
    double step=0;
};
Partials make(Wave w,double p,double f,double duty,double fade,int max){
    Partials result;
    result.step=f;
    result.count=w==sine?1:w==organ?std::min(8,max):max;
    auto z=std::polar(1.,tau*(p-std::floor(p))); C power=z;
    for(int n=1;n<=result.count;++n,power*=z) {
        auto c=coeff(w,n,duty);
        if(fade>0) c*=1-fade;
        if(n==1 && fade>0) c+=fade*C{0,-.5};
        result.v[n]=c*power*gain(n*f,.42,.45);
    }
    return result;
}
double bounded(const Partials& a,const Partials& b){
    double y=0;
    for(int i=1;i<=a.count;++i){
        if(a.v[i]==C{}) continue;
        for(int j=1;j<=b.count;++j){
            if(b.v[j]==C{}) continue;
            auto fA=i*a.step, fB=j*b.step;
            y+=2*(std::real(a.v[i]*std::conj(b.v[j]))*gain(fA-fB,.49,.50)
                 +std::real(a.v[i]*b.v[j])*gain(fA+fB,.49,.50));
        }
    }
    return y;
}
double sum(const Partials& a){
    double y=0;for(int i=1;i<=a.count;++i)y+=a.v[i].real();return 2*y;
}
void fft(std::vector<C>& a){
    int n=int(a.size());
    for(int i=1,j=0;i<n;++i){int bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
    for(int m=2;m<=n;m*=2){auto s=std::polar(1.,-tau/m);
        for(int i=0;i<n;i+=m){C w=1;for(int k=0;k<m/2;++k,w*=s){
            auto u=a[i+k], v=w*a[i+k+m/2];a[i+k]=u+v;a[i+k+m/2]=u-v;
        }}
    }
}
double db(double p){return 10*std::log10(std::max(1e-28,p));}
void spectral(std::string_view name,Wave aw,Wave bw,int a,int b,int rate,bool dyn,int ref){
    std::vector<C> test(N), expected(N*ref);
    for(int i=0;i<N;++i){
        auto p=phaseAt(i,a,b,dyn);
        test[i]=bounded(make(aw,p.a,p.da,p.width,dyn&&aw==saw?p.blend:0,limit),
                        make(bw,p.b,p.db,.5,0,limit));
    }
    for(int i=0;i<N*ref;++i){
        auto p=phaseAt(double(i)/ref,a,b,dyn);
        expected[i]=sum(make(aw,p.a,p.da,p.width,dyn&&aw==saw?p.blend:0,refLimit))
                    *sum(make(bw,p.b,p.db,.5,0,refLimit));
    }
    fft(test);fft(expected);
    double power=0,error=0,projection=0;
    const auto pole=std::exp(-tau*5/rate);
    auto dc=[pole](int k){auto z=std::polar(1.,-tau*k/N);return (1.-z)/(1.-pole*z);};
    for(int k=0;k<N/2;++k){
        auto e=expected[k]*dc(k)/double(ref), t=test[k]*dc(k);
        power+=std::norm(e);error+=std::norm(t-e);
        projection+=std::real(t*std::conj(e));
    }
    auto difference=std::abs(a-b);
    const auto amp=[&](C x,int k){return 2*std::abs(x*dc(k))/N;};
    const auto refDiff=amp(expected[difference]/double(ref),difference);
    const auto actualDiff=amp(test[difference],difference);
    const int alias=N-a-b;
    const auto foldAmp=alias>0&&alias<N/2?amp(test[alias],alias):0;
    const double gate=dyn?-35:-45;
    const auto residual=power>1e-14?db(error/power):NAN;
    std::cout<<name<<','<<rate<<','<<double(a)*rate/N<<','<<double(b)*rate/N<<','<<dyn<<','<<ref<<','
             <<residual<<','<<db(std::pow(projection/power,2))<<','<<refDiff<<','<<actualDiff<<','<<foldAmp<<','<<gate<<','
             <<(residual<gate?"pass":"fail")<<'\n';
}
void timing(int rate,int block,int instances,int callbacks){
    using clock=std::chrono::steady_clock;
    std::vector<double> single,group;
    single.reserve(callbacks*instances);group.reserve(callbacks);
    volatile double observable=0;
    for(int n=-20;n<callbacks;++n){
        auto begin=clock::now();
        for(int i=0;i<instances;++i){
            auto t=clock::now(); double total=0;
            for(int sample=0;sample<block;++sample)
                for(int v=0;v<8;++v){
                    auto p=phaseAt((n*block+sample)&4095,185+v,129+v,true);
                    auto b=make(square,p.b,p.db,.5,0,limit);
                    double left=0,right=0;
                    for(int lane=0;lane<5;++lane){
                        auto a=make(pulse,p.a*(1+.002*lane),p.da*(1+.002*lane),p.width,0,limit);
                        auto wet=bounded(a,b);
                        left+=wet*(1-.1*lane);right+=wet*(.6+.1*lane);
                    }
                    total+=left+right;
                }
            observable=total;
            if(n>=0)single.push_back(std::chrono::duration<double,std::micro>(clock::now()-t).count());
        }
        if(n>=0)group.push_back(std::chrono::duration<double,std::micro>(clock::now()-begin).count());
    }
    (void)observable;
    auto report=[&](std::vector<double>& data) {
        std::sort(data.begin(),data.end());
        auto n=data.size();
        std::cout<<','<<data[n/2]<<','<<data[n*95/100]<<','<<data[n*99/100]<<','<<data.back()<<','
            <<(data.end()-std::upper_bound(data.begin(),data.end(),block*1e6/rate));
    };
    std::cout<<rate<<','<<block<<','<<instances<<','<<callbacks;
    report(single);report(group);std::cout<<'\n';
}

void transitions(){
    constexpr double fs=48000;
    constexpr int a=1280,b=1024,fade=720;
    const double pole=std::exp(-tau*5/fs);
    const C z=std::polar(1.,-tau*(a-b)/N);
    const C h=(1.-z)/(1.-pole*z);
    double old=0,dc=0,transient=0,peak=0;
    int drySamples=0,exactDry=0;
    for(int n=0;n<4096;++n){
        const double t=double(n)/N;
        const auto dry=std::sin(tau*a*t);
        double mix=0;
        if(n>=400&&n<400+fade) mix=(n-400+1.)/fade;
        else if(n>=400+fade&&n<1900) mix=1;
        else if(n>=1900&&n<1900+fade) mix=(1900+fade-n-1.)/fade;
        if(n==400){
            auto raw=.5*std::cos(tau*(a-b)*t);
            transient=raw-.5*std::real(h*std::polar(1.,tau*(a-b)*t));
        }
        if(mix>0){
            const auto wet=bounded(make(sine,a*t,double(a)/N,.5,0,limit),
                                   make(sine,b*t,double(b)/N,.5,0,limit));
            dc=wet-old+pole*dc;
            old=wet;
            const auto causalRef=.5*std::real(h*std::polar(1.,tau*(a-b)*t))+transient*std::pow(pole,n-400);
            peak=std::max(peak,std::abs((dry+mix*(dc-dry))-((1-mix)*dry+mix*causalRef)));
        }else{
            ++drySamples;
            const auto settled=dry;
            if(settled==dry)++exactDry;
        }
    }
    std::cout<<"15 ms sine wet/dry fade peak residual,FS,"<<peak<<"\n";
    std::cout<<"Direct dry-route exact samples,"<<exactDry<<"/"<<drySamples<<"\n";
}
int main(int argc,char** argv){
    std::cout<<std::setprecision(12);
    if(argc>1 && std::string_view(argv[1])=="--transitions"){transitions();return 0;}
    if(argc>1){
        std::cout<<"rate,block,instances,groups,median_us,p95_us,p99_us,max_us,misses,group_median_us,group_p95_us,group_p99_us,group_max_us,group_misses\n";
        timing(44100,256,3,128);
        timing(192000,32,1,4096);
        return 0;
    }
    std::cout<<"pair,rate,a_hz,b_hz,dynamic,ref_factor,residual_dbc,intended_projection_db,difference_ref,difference_measured,fold_amplitude,gate,status\n";
    spectral("original-below-Nyquist",sine,sine,1180,788,48000,false,16);
    spectral("original-above-Nyquist",sine,sine,1280,1024,48000,false,16);
    spectral("original-above-Nyquist",sine,sine,1280,1024,48000,false,32);
    struct Pair{std::string_view name;Wave a,b;};
    for(int rate:{44100,48000,96000,192000})
        for(auto p:std::array{Pair{"sine/sine",sine,sine},Pair{"saw/sine",saw,sine},Pair{"square/sine",square,sine},
                              Pair{"pulse/square",pulse,square},Pair{"fold/square",fold,square},Pair{"organ/triangle",organ,tri}})
            for(auto f:std::array{std::pair{16,11},std::pair{185,129},std::pair{1280,1024}})
                for(bool dynamic:{false,true})spectral(p.name,p.a,p.b,f.first,f.second,rate,dynamic,16);
}
