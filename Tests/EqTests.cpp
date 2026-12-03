#include "PluginProcessor.h"
#include "EqPanel.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#define NOMINMAX
#include <Windows.h>

namespace
{
constexpr double pi = 3.14159265358979323846;
struct Gestures final : juce::AudioProcessorParameter::Listener
{
    int begin = 0, end = 0, edits = 0;
    void parameterValueChanged(int, float) override { ++edits; }
    void parameterGestureChanged(int, bool starting) override { if (starting) ++begin; else ++end; }
};

void stateCheck(bool condition, const char* reason)
{
    if (!condition) throw std::runtime_error(reason);
}

std::complex<double> analogReference(oscira::EqBandSettings b, double rate, double frequency)
{
    const auto cutoff = std::min<double>(b.frequency, std::min(20000.0, rate*.45));
    const std::complex<double> s(0, std::tan(pi*frequency/rate)/std::tan(pi*cutoff/rate));
    const auto a = std::pow(10.0, b.gain / 40.0), q = double(b.q);
    const auto square = s*s;
    const auto denominator = square+s/q+1.0;
    switch (b.type)
    {
        case oscira::EqType::bell: return (square+s*a/q+1.0)/(square+s/(a*q)+1.0);
        case oscira::EqType::lowShelf:
        {
            const auto middle = std::sqrt(2*a)*s;
            return a*(square+middle+a)/(a*square+middle+1.0);
        }
        case oscira::EqType::highShelf:
        {
            const auto middle = std::sqrt(2*a)*s;
            return a*(a*square+middle+1.0)/(square+middle+a);
        }
        case oscira::EqType::highPass: return square/denominator;
        case oscira::EqType::lowPass: return 1.0/denominator;
        case oscira::EqType::notch: return (square+1.0)/denominator;
    }
    return 1;
}

void testResponses()
{
    double largest = 0;
    for (double rate : {44100., 48000., 96000., 192000.})
        for (int type = 0; type < 6; ++type)
            for (float cutoff : {20.f, 470.f, 20000.f})
                for (float gain : {-18.f, 0.f, 18.f})
                    for (float q : {.3f, .70710678f, 12.f})
                    {
                        const oscira::EqBandSettings band {true, static_cast<oscira::EqType>(type), cutoff, gain, q};
                        const oscira::EqResponseBand dsp {oscira::designEq(band, rate)};
                        for (double probe : {20., 39., 91., 470., 1500., 18500., rate*.49})
                        {
                            const auto z = std::polar(1.0, -2*pi*probe/rate);
                            const auto reference = analogReference(band,rate,probe);
                            const auto actual = dsp.response(z,z*z);
                            const auto error = std::abs(reference-actual);
                            largest = std::max(largest,error);
                            stateCheck(error < 2e-7 + std::abs(reference)*1e-6,
                                       "EQ complex response exceeded absolute/relative reference tolerance");
                        }
                    }
    std::cout << "PASS: independent complex EQ reference, six types / four rates / range extremes, max error " << largest << '\n';

}

std::array<float,128> signal(size_t offset)
{
    std::array<float,128> values {};
    for (size_t i=0;i<values.size();++i)
        values[i] = float(.021*std::sin(.083*double(offset+i)) + .011*std::sin(.371*double(offset+i)));
    return values;
}

void testFilterAndTransitions()
{
    constexpr double rate = 48000;
    oscira::ParametricEq effect;
    effect.prepare(rate);
    effect.responseMailbox().setActive(true);
    oscira::EqSettings settings;
    settings.enabled = true;
    auto& band = settings.bands[0];
    band = {true, oscira::EqType::bell, 850, 8, 1.7f};
    const auto c = oscira::designEq(band,rate);
    double x1=0, x2=0, y1=0, y2=0, peakError=0;
    for (int frame=0;frame<960;frame+=120)
    {
        auto left = signal(static_cast<size_t>(frame));
        const auto dry = left;
        std::array<float,128> right {};
        stateCheck(effect.update(settings), "EQ did not schedule activation");
        effect.process(left.data(),right.data(),120);
        for (int i=0;i<120;++i)
        {
            const auto x=double(dry[size_t(i)]);
            const auto wet=c[0]*x+c[1]*x1+c[2]*x2-c[3]*y1-c[4]*y2;
            x2=x1;x1=x;y2=y1;y1=wet;
            const auto w=std::min(1., double(frame+i+1)/720.);
            peakError=std::max(peakError,std::abs(left[size_t(i)]-(x+w*(wet-x))));
            stateCheck(right[size_t(i)]==0, "Stereo EQ state leaked to the silent lane");
        }
    }
    stateCheck(peakError < 2e-7, "Cold EQ fade differs from causal direct-form-I reference");

    oscira::ParametricEq split;
    split.prepare(rate);
    effect.prepare(rate);
    for (int block=0;block<140;++block)
    {
        const auto offset=static_cast<size_t>(block*128);
        settings.enabled=block<120 && block%9!=0;
        for (size_t j=0;j<settings.bands.size();++j)
        {
            const auto type=(block/2+int(j))%6;
            settings.bands[j]={true,static_cast<oscira::EqType>(type),
                float(25+((block*741+int(j)*1321)%19975)),float(block%2 ? 12 : -8),float(.3 + (block%12))};
        }
        auto a=signal(offset), b=a, identical=a;
        if(effect.update(settings)) effect.process(a.data(),nullptr,int(a.size()));
        if(split.update(settings))
        {
            split.process(b.data(),nullptr,23);
            split.process(b.data()+23,nullptr,105);
        }
        for(size_t i=0;i<a.size();++i)
        {
            stateCheck(a[i]==b[i], "EQ state depends on variable block subdivision");
            stateCheck(std::isfinite(a[i]) && std::abs(a[i])<30, "Interrupted EQ automation produced unstable output");
            if(block>=136) stateCheck(a[i]==identical[i], "EQ bypass did not settle to exact dry");
        }
    }
    effect.publishResponse();
    oscira::EqResponse response;
    stateCheck(effect.responseMailbox().read(response), "EQ response snapshot unavailable");
    for (const auto& stage : response.bands)
        stateCheck(stage.from==oscira::eqIdentity, "Retired EQ was not displayed as flat");
    std::cout << "PASS: causal fade, mono, stereo, block splitting, interrupted automation, response snapshot and exact settled bypass; error " << peakError << '\n';
}


void testCascade()
{
    for (const auto rate : {44100., 48000., 96000., 192000.})
    {
        oscira::ParametricEq eq;
        eq.prepare(rate);
        auto settings = oscira::EqSettings {};
        settings.enabled = true;
        const std::array<float,6> frequencies {100, 250, 760, 2400, 6300, 12000};
        for (size_t i = 0; i < settings.bands.size(); ++i)
            settings.bands[i] = {true, static_cast<oscira::EqType>(i), frequencies[i], i % 2 == 0 ? 7.f : -6.f, 1.2f};
        std::array<float,4096> warm {};
        stateCheck(eq.update(settings), "Six-band EQ did not activate");
        eq.process(warm.data(), nullptr, int(warm.size()));
        stateCheck(std::all_of(warm.begin(), warm.end(), [](auto s) { return s == 0; }), "Silent EQ produced output");

        std::vector<float> impulse(32768);
        impulse[0] = 1;
        eq.process(impulse.data(), nullptr, int(impulse.size()));
        eq.responseMailbox().setActive(true);
        eq.publishResponse();
        oscira::EqResponse response;
        stateCheck(eq.responseMailbox().read(response), "Six-band response snapshot missing");
        for (const double hz : {20., 100., 250., 760., 2400., 6300., 12000., 17000., 19990.})
        {
            const auto z = std::polar(1., -2*pi*hz/rate);
            std::complex<double> actual = 0, phase = 1, reference = 1, displayed = 1;
            for (auto sample : impulse) { actual += double(sample)*phase; phase *= z; }
            for (const auto& band : settings.bands) reference *= analogReference(band,rate,hz);
            for (const auto& band : response.bands) displayed *= band.response(z,z*z);
            stateCheck(std::abs(actual-reference) < 3e-6 && std::abs(displayed-reference) < 2e-7,
                       "Cascaded EQ or displayed snapshot did not match the independent response");
        }
    }
    std::cout << "PASS: six-band impulse and effective graph snapshot match independent complex response at four rates; exact silent activation\n";
}

void testState()
{
    StratumProcessor synth(true);
    auto* eq = synth.parameters.state.getParameter(Parameters::eqEnableId);
    auto* frequency = synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqFrequency));
    stateCheck(!synth.parameters.readEq().enabled, "EQ global default must be off");
    eq->setValueNotifyingHost(1);
    frequency->setValueNotifyingHost(.61f);
    const auto before=synth.patch.capture();
    stateCheck(synth.patch.assign(0,Parameters::eqId(0,Parameters::eqGain),.15f,.8f)
            && synth.patch.assign(0,Parameters::eqId(0,Parameters::eqQ),.7f,.3f), "Continuous EQ macro targets rejected");

    synth.patch.macroGesture(0,true);
    synth.patch.applyMacro(0,.75f,true);
    synth.patch.macroGesture(0,false);
    const auto edited = synth.patch.capture();
    const auto mappedQ = synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqQ))->getValue();
    const auto mappedGain = synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqGain))->getValue();
    stateCheck(std::abs(mappedQ-.4f)<1e-5f && std::abs(mappedGain-.6375f)<1e-5f,
               "Inverted or normal EQ macro mapping changed");
    stateCheck(synth.patch.restore(edited) && synth.patch.get().macros[0].targets.size()==2
            && synth.patch.get().macros[0].value==.75f
            && synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqQ))->getValue()==mappedQ
            && synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqGain))->getValue()==mappedGain,
               "EQ macro state round trip changed targets, position or mapped parameters");
    auto old=before.createCopy();
    for(int i=old.getNumChildren();i-- > 0;)
        if(old.getChild(i).getProperty("id").toString().startsWith("fx.eq."))
            old.removeChild(i,nullptr);
    synth.parameters.restore(old);
    stateCheck(!synth.parameters.readEq().enabled && std::abs(synth.parameters.readEq().bands[0].frequency-30)<1e-4f,
               "Edited EQ instance did not reset missing old-state parameters");
    stateCheck(synth.patch.restore(before) && synth.parameters.readEq().enabled
            && std::abs(frequency->getValue()-.61)<1e-6, "EQ state round trip changed a value");
    stateCheck(synth.getLatencySamples()==49, "EQ changed precision latency");
    std::cout << "PASS: EQ state migration, continuous macro eligibility and 49-sample latency\n";
}
}

void testParametricEq()
{
    testResponses();
    testCascade();
    testFilterAndTransitions();
    oscira::ParametricEq stereo;
    stereo.prepare(48000);
    oscira::ParametricEq mono;
    mono.prepare(48000);
    auto settings = oscira::EqSettings {};
    settings.enabled = true;
    settings.bands[0] = {true, oscira::EqType::notch, 20, 0, 12};
    {
        const juce::ScopedNoDenormals guard;
        for (int i = 0; i < 32; ++i)
        {
            auto dry = signal(size_t(i)*128);
            if (i < 10) dry.fill(std::numeric_limits<float>::denorm_min());
            auto left = dry, right = dry;
            stereo.update(settings);
            mono.update(settings);
            stereo.process(left.data(),right.data(),int(left.size()));
            mono.process(dry.data(),nullptr,int(dry.size()));
            stateCheck(left==dry && right==dry, "Mono and both stereo lanes diverged");
            if (i < 10)
                stateCheck(std::all_of(dry.begin(), dry.end(), [](float v) { return v==0; }),
                           "The host denormal guard did not suppress subnormal input");
        }
    }
    std::cout << "PASS: exact mono/stereo agreement and denormal guard; EQ state including transition and snapshot "
              << sizeof(oscira::ParametricEq) << " bytes, no dynamic block scratch\n";

    testState();
    StratumProcessor synth(true);
    oscira::OutputAnalysis analysis;
    EqPanel panel(synth.parameters, synth.eqResponse(), analysis);
    panel.setSize(1072,425);
    auto* frequency = synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqFrequency));
    auto* gain = synth.parameters.state.getParameter(Parameters::eqId(0,Parameters::eqGain));
    Gestures changedFrequency, unchangedGain;
    frequency->addListener(&changedFrequency);
    gain->addListener(&unchangedGain);
    const auto now = juce::Time::getCurrentTime();
    const juce::Point<float> start {50 + 971 * float(std::log(1.5)/std::log(1000.)), 61 + 234*.5f};
    const auto event = [&](juce::Point<float> where, bool dragging)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), where,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0,0,0,0,0,
            &panel, &panel, now, start, now, 1, dragging);
    };
    juce::Component& graph = panel;
    graph.mouseDown(event(start,false));
    graph.mouseDrag(event(start+juce::Point<float>(70,35),true));
    graph.mouseUp(event(start+juce::Point<float>(70,35),true));
    frequency->removeListener(&changedFrequency);
    gain->removeListener(&unchangedGain);
    stateCheck(changedFrequency.begin==1 && changedFrequency.end==1 && changedFrequency.edits>0
            && unchangedGain.begin==0 && unchangedGain.edits==0, "Pass node changed its parked gain or missed frequency gesture");
    std::cout << "PASS: EQ graph gesture touched the requested axis and preserved parked gain\n";
}

int renderEqEditor(const juce::File& folder)
{
    folder.createDirectory();
    StratumProcessor synth(true);
    synth.prepareToPlay(48000,256);
    auto set=[&](const char* id,float v)
    {
        auto* p=synth.parameters.state.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    };
    set(Parameters::eqEnableId,1);
    for(size_t i=0;i<oscira::eqBandCount;++i)
    {
        set(Parameters::eqId(i,Parameters::eqBandEnabled),1);
        set(Parameters::eqId(i,Parameters::eqGain),i==2?-4.0f:i==3?3.0f:0.0f);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(synth.createEditor());
    juce::Component host;
    host.addToDesktop(juce::ComponentPeer::windowIsTemporary);
    host.setBounds(-20000,-20000,1800,1200);
    host.setVisible(true);
    host.addAndMakeVisible(*editor);
    const auto find = [](auto&& search, juce::Component& c, const juce::String& label) -> juce::TextButton*
    {
        if(auto* b=dynamic_cast<juce::TextButton*>(&c); b && b->getButtonText()==label) return b;
        for(auto* child:c.getChildren())
            if(auto* b=search(search,*child,label)) return b;
        return nullptr;
    };
    auto* effects=find(find,*editor,"Effects");
    stateCheck(effects!=nullptr,"Effects tab missing");
    effects->onClick();
    auto* eq=find(find,*editor,"EQ");
    stateCheck(eq!=nullptr,"EQ subview missing");
    eq->onClick();
    stateCheck(oscira::AnalysisCapture::source(synth.analysisCapture().token())==oscira::MonitorSource::preEq,
               "EQ subview did not claim the private spectrum source");
    juce::AudioBuffer<float> audio(2,256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1,57,.6f),0);
    for(int i=0;i<35;++i) {synth.processBlock(audio,midi);midi.clear();}
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 180;
    do
    {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        juce::Thread::sleep(4);
    } while (juce::Time::getMillisecondCounterHiRes() < deadline);
    oscira::EqResponse displayed;
    stateCheck(synth.eqResponse().read(displayed) && displayed.sampleRate == 48000
               && displayed.bands[0].from != oscira::eqIdentity, "EQ render did not receive the applied response");
    for(int scale : {75,85,100,110,125,140})
    {
        editor->setSize(1120*scale/100,740*scale/100);
        const auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        juce::MemoryOutputStream bytes;
        stateCheck(juce::PNGImageFormat().writeImageToStream(image,bytes), "EQ screenshot encoding failed");
        stateCheck(folder.getChildFile("EQ-"+juce::String(scale)+".png").replaceWithData(bytes.getData(),bytes.getDataSize()),
                   "EQ screenshot writing failed");
    }

    auto* live=find(find,*editor,"Live");
    stateCheck(live!=nullptr,"Live tab missing");
    live->onClick();
    stateCheck(oscira::AnalysisCapture::source(synth.analysisCapture().token())==oscira::MonitorSource::finalOutput,
               "Leaving EQ did not restore the Live selector");
    stateCheck(HeapValidate(GetProcessHeap(),0,nullptr)!=FALSE,"EQ editor heap invalid");
    return 0;
}
