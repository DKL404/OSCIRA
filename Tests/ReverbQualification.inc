
namespace reverbQualification
{
using Samples = std::vector<std::array<float,2>>;
struct Metrics
{
    double peak = 0, energy = 0, rms = 0, correlation = 0;
};

Metrics measure(const Samples& data, size_t begin, size_t end)
{
    Metrics m;
    double left = 0, right = 0, cross = 0;
    end = std::min(data.size(),end);
    for (size_t i=begin; i<end; ++i)
    {
        const double l=data[i][0], r=data[i][1];
        require(std::isfinite(l) && std::isfinite(r), "Nonfinite reverb qualification sample");
        left+=l*l; right+=r*r; cross+=l*r;
        m.peak=std::max({m.peak,std::abs(l),std::abs(r)});
    }
    m.energy=(left+right)*.5;
    if(end>begin) m.rms=std::sqrt(m.energy/double(end-begin));
    if(left>0 && right>0) m.correlation=cross/std::sqrt(left*right);
    return m;
}

struct Tail { double broadband=0, low=0, high=0; };

Tail decay(const Samples& data, int rate, size_t begin)
{
    std::vector<std::array<double,3>> energy(data.size());
    std::array<double,2> lp {}, highLp {};
    const double lowCoefficient=1-std::exp(-2*juce::MathConstants<double>::pi*500/rate);
    const double highCoefficient=1-std::exp(-2*juce::MathConstants<double>::pi*4000/rate);
    for(size_t i=0; i<data.size(); ++i)
        for(size_t c=0; c<2; ++c)
        {
            const double x=data[i][c];
            lp[c]+=lowCoefficient*(x-lp[c]);
            highLp[c]+=highCoefficient*(x-highLp[c]);
            energy[i][0]+=x*x;
            energy[i][1]+=lp[c]*lp[c];
            energy[i][2]+=(x-highLp[c])*(x-highLp[c]);
        }
    std::array<double,3> result {};
    for(size_t b=0; b<result.size(); ++b)
    {
        for(size_t i=data.size()-1; i>begin; --i) energy[i-1][b]+=energy[i][b];
        const auto full=energy[begin][b];
        if(full<=1e-15) continue;
        size_t i=begin, first=0;
        for(;i<data.size();++i)
        {
            if(first==0 && energy[i][b]<=full*.316227766) first=i;
            if(first!=0 && energy[i][b]<=full*.00316227766) {result[b]=3.*double(i-first)/rate;break;}
        }
    }
    return {result[0], result[1], result[2]};
}

void set(StratumProcessor& instrument, const char* id, float native)
{
    auto* p=instrument.parameters.state.getParameter(id);
    require(p!=nullptr,"Unknown diagnostic parameter");
    p->setValueNotifyingHost(p->convertTo0to1(native));
}

Samples compiled(vst::IComponent& component, StratumProcessor& patch, int rate, int channels,
                 const std::vector<int>& notes, float velocity, double hold, double tail)
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    IAudioProcessor* raw=nullptr;
    require(component.queryInterface(INLINE_UID_OF(IAudioProcessor),reinterpret_cast<void**>(&raw))==kResultOk,
            "Diagnostic VST3 audio interface missing");
    const auto release=[](IAudioProcessor* p){p->release();};
    std::unique_ptr<IAudioProcessor,decltype(release)> audio(raw,release);
    SpeakerArrangement layout=channels==1?SpeakerArr::kMono:SpeakerArr::kStereo;
    require(audio->setBusArrangements(nullptr,0,&layout,1)==kResultOk,"Diagnostic layout rejected");
    constexpr int block=256;
    ProcessSetup setup {kOffline,kSample32,block,double(rate)};
    juce::MemoryBlock blob;
    patch.getStateInformation(blob);
    StateStream state(blob);
    require(component.setState(&state)==kResultOk && audio->setupProcessing(setup)==kResultOk
            && component.activateBus(kAudio,kOutput,0,true)==kResultOk
            && component.activateBus(kEvent,kInput,0,true)==kResultOk
            && component.setActive(true)==kResultOk && audio->setProcessing(true)==kResultOk
            && audio->getLatencySamples()==49,"Cannot activate compiled instrument for diagnosis");
    const size_t off=size_t(hold*rate), count=off+size_t(tail*rate);
    Samples out(count);
    NoteEvents events;
    std::array<float,block> l{},r{};
    float* pointers[]{l.data(),r.data()};
    AudioBusBuffers bus;
    bus.numChannels=channels;bus.channelBuffers32=pointers;
    ProcessData data;
    data.processMode=kOffline;data.symbolicSampleSize=kSample32;data.numOutputs=1;
    data.outputs=&bus;data.inputEvents=&events;
    for(size_t start=0;start<count;start+=block)
    {
        const auto length=std::min<size_t>(block,count-start);
        data.numSamples=int(length);
        events.count=0;
        for (size_t location : {size_t(0),off})
        {
            if(location<start || location>=start+length) continue;
            for(size_t n=0;n<notes.size();++n)
            {
                auto& event=events.events[size_t(events.count++)];
                event={};event.sampleOffset=int(location-start);
                event.type=location==0?Event::kNoteOnEvent:Event::kNoteOffEvent;
                if(location==0)
                {
                    event.noteOn.noteId=int32(n);event.noteOn.pitch=int16(notes[n]);event.noteOn.velocity=velocity;
                }
                else {event.noteOff.noteId=int32(n);event.noteOff.pitch=int16(notes[n]);}
            }
        }
        require(audio->process(data)==kResultOk,"Diagnostic VST3 render failed");
        for(size_t i=0;i<length;++i) out[start+i]={l[i],channels==1?l[i]:r[i]};
    }
    require(audio->setProcessing(false)==kResultOk && component.setActive(false)==kResultOk,"Diagnostic deactivate failed");
    return out;
}

void write(const juce::File& folder,const juce::String& name,const Samples& data,int rate,double scale=1)
{
    auto file=folder.getChildFile(name+".wav");
    std::unique_ptr<juce::OutputStream> stream=file.createOutputStream();
    if(stream) stream->setPosition(0);
    juce::WavAudioFormat wav;
    auto writer=wav.createWriterFor(stream,juce::AudioFormatWriterOptions{}.withSampleRate(rate)
                                     .withNumChannels(2).withBitsPerSample(24));
    require(writer!=nullptr,"Could not open qualification WAV");
    juce::AudioBuffer<float> buffer(2,int(data.size()));
    for(size_t i=0;i<data.size();++i)
        for(int c=0;c<2;++c) buffer.setSample(c,int(i),float(data[i][size_t(c)]*scale));
    require(writer->writeFromAudioSampleBuffer(buffer,0,int(data.size())),"Could not write qualification WAV");
}

double db(double gain) { return 20*std::log10(std::max(1e-15,gain)); }

void row(const char* suite,int rate,int channels,int wave,double hold,int room,double time,int damp,int mix,
         const Samples& y,const Samples& dry)
{
    const auto end=size_t(rate*hold);
    const auto m=measure(y,0,y.size());
    const auto x=measure(dry,0,dry.size());
    const auto active=measure(y,0,end);
    const auto dryActive=measure(dry,0,end);
    const auto early=measure(y,end,end+size_t(rate*.08));
    const auto late=measure(y,end+size_t(rate*.08),y.size());
    const auto final=measure(y,y.size()-size_t(rate*.25),y.size());
    const auto t=decay(y,rate,end+size_t(rate*.055));
    std::cout<<suite<<','<<rate<<','<<channels<<','<<wave<<','<<hold<<','<<room<<','<<time<<','<<damp<<','<<mix
             <<','<<x.peak<<','<<dryActive.rms<<','<<m.peak<<','<<active.rms<<','<<db(std::sqrt(m.energy/std::max(x.energy,1e-15)))
             <<','<<m.energy/rate<<','<<early.energy/rate<<','<<late.energy/rate<<','<<t.broadband<<','<<t.low<<','<<t.high
             <<','<<m.correlation<<','<<final.rms<<'\n';
}

void sweep(vst::IComponent& component)
{
    StratumProcessor patch(true);
    for(int rate : {44100,48000,96000,192000})
        for(int channels : {1,2})
            for(int wave : {0,1,2})
                for(double hold : {.012,.65})
                {
                    patch.patch.resetToDefaults();
                    set(patch,"oscA.waveform",wave==1?1.f:0.f);
                    set(patch,"oscA.level",wave==2?0.f:85.f);
                    set(patch,"noise.level",wave==2?55.f:0.f);
                    set(patch,"ampEnv.attack",2); set(patch,"ampEnv.release",2);
                    const auto render=[&]{return compiled(component,patch,rate,channels,{57},.78f,hold,4.3);};
                    auto dry=render();
                    for(int room : {20,50,80})
                    {
                        const float time=room==20?.45f:room==50?1.35f:2.9f;
                        const int damping=room==20?20:room==50?50:80;
                        set(patch,"fx.reverb.size",float(room));set(patch,"fx.reverb.decay",time);
                        set(patch,"fx.reverb.damping",float(damping));set(patch,"fx.reverb.width",85);
                        set(patch,"fx.reverb.enabled",1);
                        Samples full;
                        for(int mix : {100,0,25,50,75})
                        {
                            set(patch,"fx.reverb.mix",float(mix));
                            auto result=render();
                            row("compiled",rate,channels,wave,hold,room,time,damping,mix,result,dry);
                            if(mix==100) full=std::move(result);
                            else if(wave!=2)
                            {
                                const auto gain=double(mix)*.01;
                                double error=0;
                                for(size_t i=0;i<result.size();++i)
                                    for(size_t ch=0;ch<2;++ch)
                                        error=std::max(error,std::abs(result[i][ch]-(dry[i][ch]*(1-gain)+full[i][ch]*gain)));
                                require(error<3e-6,"Compiled dry/wet mix exceeded linear reference tolerance");
                            }
                        }
                    }
                }
}

Samples nativeTap(const juce::ValueTree& state, oscira::MonitorSource source,const std::vector<int>& notes)
{
    constexpr int rate=48000, block=256;
    StratumProcessor processor(true,0x4f534349524139abULL);
    require(processor.patch.restore(state),"Native tap could not restore patch");
    processor.prepareToPlay(rate,block);
    processor.analysisCapture().select(source);
    juce::AudioBuffer<float> audio(2,block);
    juce::MidiBuffer midi;
    std::array<oscira::AnalysisCapture::Frame,block> frames;
    Samples samples;
    for(int n=0;n<300;++n)
    {
        midi.clear();
        for(int key:notes)
        {
            if(n==0) midi.addEvent(juce::MidiMessage::noteOn(1,key,.78f),0);
            if(n==225) midi.addEvent(juce::MidiMessage::noteOff(1,key),0);
        }
        processor.processBlock(audio,midi);
        const auto count=processor.analysisCapture().read(frames.data(),frames.size());
        require(count==block,"A native signal monitor lost frames");
        for(size_t i=0;i<count;++i) samples.push_back({frames[i].left,frames[i].right});
    }
    return samples;
}

void impulses()
{
    for(int rate : {44100,48000,96000,192000})
        for(int channels : {1,2})
            for(int room : {20,50,80})
                for(int damping : {20,80})
                {
                    constexpr int block=256;
                    const float time=room==20?.45f:room==50?1.35f:2.9f;
                    EffectsRack rack(true);
                    rack.prepare(rate);
                    EffectsSettings settings;
                    settings.reverb={true,float(room)*.01f,time,float(damping)*.01f,.85f,1.f};
                    juce::AudioBuffer<float> out(channels,block);
                    Samples response(size_t(rate)*4), x(response.size());
                    x[0]={.10f,.10f};
                    for(size_t start=0;start<response.size();start+=block)
                    {
                        out.clear();
                        if(start==0) for(int c=0;c<channels;++c) out.setSample(c,0,.10f);
                        rack.process(out,settings,120.);
                        for(size_t j=0;j<std::min<size_t>(block,response.size()-start);++j)
                            response[start+j]={out.getSample(0,int(j)),out.getSample(channels-1,int(j))};
                    }
                    row("rack-impulse",rate,channels,-1,.004,room,time,damping,100,response,x);
                }
}

void audition(vst::IComponent& component,const juce::File& folder)
{
    constexpr int rate=48000;
    StratumProcessor patch(true);
    const juce::TemporaryFile isolated(".oscira-gain-audit");
    PresetLibrary library(isolated.getFile(),true);
    const auto entries=library.scan();
    int num=0;
    for(const auto* label:{"Dark Matter","Event Horizon","Solar Flare","Glass Circuit","Midnight Keys"})
    {
        ++num;
        const auto entry=std::find_if(entries.begin(),entries.end(),[&](const auto& item){return item.metadata.name==label;});
        require(entry!=entries.end() && library.load(patch.patch,*entry),"Diagnostic preset unavailable");
        const auto stored=patch.patch.capture();
        const std::vector<int> notes=(num==2||num==5)?std::vector<int>{55,59,62}:
                                      std::vector<int>{num==1?36:num==3?67:60};
        const double hold=num==4?.36:1.2;
        const auto render=[&]{return compiled(component,patch,rate,2,notes,.78f,hold,3.8);};
        const auto native=[&](const char* id)
        {
            auto* p=patch.parameters.state.getParameter(id);
            return p->convertFrom0to1(p->getValue());
        };
        for(auto view : {oscira::MonitorSource::oscillatorA,oscira::MonitorSource::oscillatorB,
                         oscira::MonitorSource::preFx,oscira::MonitorSource::preEq,oscira::MonitorSource::postFx,oscira::MonitorSource::finalOutput})
        {
            const auto samples=nativeTap(stored,view,notes);
            const auto levels=measure(samples,0,size_t(hold*rate));
            std::cout<<"tap,"<<label<<','<<int(view)<<','<<levels.peak<<','<<levels.rms<<'\n';
        }
        auto before=render();
        write(folder,juce::String(label)+" - 01 original",before,rate);
        set(patch,"fx.reverb.enabled",0);
        auto bypass=render();
        write(folder,juce::String(label)+" - 02 reverb bypass",bypass,rate);
        set(patch,"fx.distortion.enabled",0);
        auto cleanDry=render();
        const auto x=measure(cleanDry,0,size_t(hold*rate));
        const auto originalMix=native("fx.reverb.mix");
        const auto mix=entry->metadata.category=="Bass"?18.f:std::max(20.f,originalMix);
        set(patch,"fx.reverb.enabled",1);
        set(patch,"fx.reverb.mix",mix);
        set(patch,"fx.reverb.size",55);
        set(patch,"fx.reverb.decay",2.4f);
        set(patch,"fx.reverb.damping",54);
        const auto clean=render();
        write(folder,juce::String(label)+" - 03 clean reverb",clean,rate);
        set(patch,"fx.reverb.enabled",0);
        set(patch,"fx.distortion.enabled",1);
        set(patch,"fx.distortion.algorithm",0);
        set(patch,"fx.distortion.drive",16);
        set(patch,"fx.distortion.mix",100);
        set(patch,"fx.distortion.output",0);
        const auto drivenDry=render();
        const auto y=measure(drivenDry,0,size_t(hold*rate));
        set(patch,"fx.reverb.enabled",1);
        const auto driven=render();
        write(folder,juce::String(label)+" - 04 driven reverb",driven,rate);
        set(patch,"fx.reverb.enabled",0);
        set(patch,"fx.distortion.output",float(db(x.rms/y.rms)));
        const auto matchedDry=render();
        const auto z=measure(matchedDry,0,size_t(hold*rate));
        require(std::abs(db(z.rms/x.rms))<.6,"Could not match pre-reverb drive levels");
        set(patch,"fx.reverb.enabled",1);
        const auto matched=render();
        write(folder,juce::String(label)+" - 05 driven input matched",matched,rate);
        set(patch,"fx.reverb.mix",std::min(50.f,mix+14));
        set(patch,"fx.reverb.decay",3.1f);
        set(patch,"fx.reverb.damping",43);
        set(patch,"fx.distortion.enabled",0);
        const auto proposal=render();
        write(folder,juce::String(label)+" - 06 reverb settings trial",proposal,rate);
        if (entry->metadata.category!="Bass")
        {
            const auto rev=measure(proposal,0,size_t(hold*rate)).rms;
            const auto reference=measure(clean,0,size_t(hold*rate)).rms;
            write(folder,juce::String(label)+" - 07 trial playback matched",proposal,rate,reference/rev);
        }
        const auto emit=[&](const char* mode,const Samples& sample,const Samples& direct)
        {
            const auto end=size_t(hold*rate);
            const auto total=measure(sample,0,end);
            const auto dry=measure(direct,0,end);
            const auto final=measure(sample,end+size_t(rate*.20),end+size_t(rate*1.4));
            Samples wetOnly(sample.size());
            const auto amount=mode==std::string_view("trial")?std::min(50.f,mix+14):mix;
            for(size_t j=0;j<sample.size();++j)
                for(size_t c=0;c<2;++c) wetOnly[j][c]=sample[j][c]-direct[j][c]*(1-amount*.01f);
            const auto diff=measure(wetOnly,0,wetOnly.size());
            std::cout<<"patch,"<<label<<','<<mode<<','<<total.peak<<','<<total.rms<<','<<dry.rms<<','<<final.rms<<','<<diff.rms<<'\n';
        };
        emit("clean",clean,cleanDry);emit("driven",driven,drivenDry);
        emit("driven-matched",matched,matchedDry);emit("trial",proposal,cleanDry);
        for(const auto& variant : {std::make_pair("original",&before),std::make_pair("as-shipped-bypass",&bypass)})
        {
            const auto m=measure(*variant.second,0,size_t(hold*rate));
            std::cout<<"original,"<<label<<','<<variant.first<<','<<m.peak<<','<<m.rms<<'\n';
        }
    }
}


double highFraction(const Samples& data, size_t count, int rate)
{
    std::array<double,2> previous {}, smooth {};
    const auto a = 1 - std::exp(-2 * juce::MathConstants<double>::pi * 3500 / rate);
    double high = 0, total = 0;
    for (size_t i = 0; i < count; ++i)
        for (size_t c = 0; c < 2; ++c)
        {
            const double x = data[i][c];
            previous[c] += a * (x - previous[c]);
            const double first = x - previous[c];
            smooth[c] += a * (first - smooth[c]);
            const double second = first - smooth[c];
            high += second * second;
            total += x * x;
        }
    return high / std::max(total, 1e-15);
}

void driveSweep(vst::IComponent& component)
{
    StratumProcessor patch(true);
    for (int rate : {44100,48000,96000,192000})
        for (int wave : {0,1,2})
        {
            constexpr double hold=.7;
            const auto end=size_t(rate*hold);
            const auto tailStart=end+size_t(rate*.035), tailEnd=end+size_t(rate*.8);
            patch.patch.resetToDefaults();
            set(patch,"oscA.waveform",wave==1?1.f:0.f);
            set(patch,"oscA.level",wave==2?0.f:85.f);
            set(patch,"noise.level",wave==2?55.f:0.f);
            set(patch,"ampEnv.attack",2);set(patch,"ampEnv.release",2);
            set(patch,"fx.reverb.decay",1.35f);
            set(patch,"fx.reverb.mix",100);
            const auto render=[&]{ return compiled(component,patch,rate,2,{57},.78f,hold,2.4); };
            const auto clean=render();
            set(patch,"fx.reverb.enabled",1);
            const auto cleanWet=render();
            set(patch,"fx.reverb.enabled",0);
            set(patch,"fx.distortion.enabled",1);
            set(patch,"fx.distortion.drive",16);
            set(patch,"fx.distortion.mix",100);
            const auto driven=render();
            const auto x=measure(clean,0,end).rms, y=measure(driven,0,end).rms;
            set(patch,"fx.reverb.enabled",1);
            const auto drivenWet=render();
            set(patch,"fx.reverb.enabled",0);
            set(patch,"fx.distortion.output",float(db(x/y)));
            const auto matched=render();
            const auto z=measure(matched,0,end).rms;
            require(std::abs(db(z/x))<.7,"Isolated distortion input level match failed");
            set(patch,"fx.reverb.enabled",1);
            const auto matchedWet=render();
            std::cout<<"drive,"<<rate<<','<<wave<<','<<db(y/x)<<','<<db(z/x)
                     <<','<<db(measure(drivenWet,tailStart,tailEnd).rms/measure(cleanWet,tailStart,tailEnd).rms)
                     <<','<<db(measure(matchedWet,tailStart,tailEnd).rms/measure(cleanWet,tailStart,tailEnd).rms)
                     <<','<<highFraction(clean,end,rate)<<','<<highFraction(matched,end,rate)<<'\n';
        }
}

void compareFactoryRevision(vst::IComponent& component, const juce::File& folder, const juce::File& original)
{
    require(folder.createDirectory().wasOk(), "Cannot create comparison folder");
    const auto archive = juce::parseXML(original);
    require(archive && archive->hasTagName("FOUNDATIONS"), "Original Foundations XML unavailable");
    const juce::TemporaryFile location(".oscira-refinement-test");
    PresetLibrary library(location.getFile(), true);
    const auto entries = library.scan();
    constexpr int rate = 48000;
    constexpr double hold = 1.2, tail = 5.0;
    for (const juce::String& name : {juce::String("Event Horizon"), juce::String("Midnight Keys")})
    {
        const auto entry = std::find_if(entries.begin(), entries.end(), [&](const auto& item) { return item.metadata.name == name; });
        require(entry != entries.end(), "Refinement preset missing");
        const juce::XmlElement* saved = nullptr;
        for (const auto* recipe : archive->getChildIterator())
            if (recipe->getStringAttribute("id") == entry->metadata.id) saved = recipe;
        require(saved != nullptr, "Original preset ID no longer exists");
        StratumProcessor oldState(true), newState(true);
        require(oldState.patch.loadFactory(*saved) && library.load(newState.patch, *entry), "Cannot restore original or refined state");

        for (const auto& pair : {std::make_pair("original", &oldState), std::make_pair("refined", &newState)})
        {
            auto& patch = *pair.second;
            for (int i = 0; i <= 2; ++i)
            {
                patch.patch.applyMacro(3, float(i)*.5f, false);
                const auto data = compiled(component, patch, rate, 2, {55,59,62}, .78f, hold, tail);
                const auto stem = name + " - " + pair.first + " - Space " + juce::String(i*50);
                write(folder, stem, data, rate);
                const auto active = measure(data, 0, size_t(hold*rate));
                const auto release = measure(data, size_t((hold+.75)*rate), size_t((hold+2.4)*rate));
                const auto total = measure(data, 0, data.size());
                const auto final = measure(data, data.size()-rate/4, data.size());
                require(total.peak < .8 && active.rms > .001 && final.rms < .0001, "Refinement audition safety gate failed");
                std::cout << "refined-patch," << name << ',' << pair.first << ',' << i*50 << ','
                          << total.peak << ',' << active.rms << ',' << release.rms << ',' << final.rms << '\n';

                // Exact raw float files provide a bit-level comparison across the two VST3 binaries.
                if (std::string_view(pair.first) == "original")
                    require(folder.getChildFile(stem+".f32").replaceWithData(data.data(), data.size()*sizeof(Samples::value_type)),
                            "Could not write previous state parity samples");
            }
        }
    }
}
void run(vst::IComponent& component,const juce::File& folder,bool driveOnly)
{
    require(folder.createDirectory().wasOk(),"Cannot create investigation folder");
    if (driveOnly)
    {
        driveSweep(component);
        return;
    }
    audition(component,folder);
    impulses();
    sweep(component);
    std::cout<<"PASS: compiled instrument sweep, dry/wet decomposition, rack impulse and crossover audition\n";
}
}
