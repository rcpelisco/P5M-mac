#include "macAudioReserve.h"
#include "macAudioRing.h"
#include <cassert>
#include <cmath>
#include <thread>
#include <algorithm>
#include <array>
#include <vector>

int main() {
    {
        using p5m::audio::Reserve;
        constexpr uint64_t s=1'000'000;
        uint64_t now=1000*s;
        const auto window=[&](Reserve &r,double goal,double gap,bool spare=true) {
            now+=10*s; return r.afterWindow(goal,8,gap,spare,now);
        };
        Reserve calm;
        double goal=47.5;
        for(int i=0;i<18;++i) goal=window(calm,goal,37);
        assert(goal==40); // never below the packet spacing
        // Three clean windows in a row: a bad one starts the count again.
        assert(window(calm,goal,20)==40);
        assert(window(calm,goal,20)==40);
        assert(window(calm,goal,20,false)==40);
        assert(window(calm,goal,20)==40);
        assert(window(calm,goal,20)==40);
        assert(window(calm,goal,20)==37.5);

        // One hiccup: as far as the gap needs, never past the calm ceiling.
        assert(calm.raised(30,50.4,now)==55);
        assert(calm.raised(30,110,now)==30);
        assert(calm.raised(79,82,now)==80);
        // The same stall emptying the queue again is not a second hiccup.
        Reserve rough;
        rough.dropout(now); rough.dropout(now+2*s);
        assert(rough.raised(80,95,now+2*s)==80);
        // A second one soon after: the ceiling opens, but not for an outage.
        now+=60*s; rough.dropout(now);
        assert(rough.raised(80,95,now)==97.5);
        assert(rough.raised(80,118,now)==120);
        assert(rough.raised(70,118,now)==120);
        assert(!rough.covers(80,170,now)&&rough.raised(80,170,now)==80);
        // Held for two minutes, then given back in bigger steps down to the
        // calm ceiling and in small ones from there.
        goal=120;
        for(int i=0;i<11;++i) goal=window(rough,goal,30);
        assert(goal==120);
        for(int i=0;i<4;++i) goal=window(rough,goal,30);
        assert(goal==110);
        for(int i=0;i<9;++i) goal=window(rough,goal,30);
        assert(goal==80);
        for(int i=0;i<3;++i) goal=window(rough,goal,30);
        assert(goal==77.5);
        // Long over: the next hiccup is an ordinary one again.
        now+=600*s; rough.dropout(now);
        assert(rough.raised(79,95,now)==80);
    }

    {
        // Lateness against the most punctual packet, not the one before.
        p5m::audio::Lateness lateness;
        const auto late=[&](double due,double by) { return lateness.late(5000+due+by,due); };
        for(int i=0;i<100;++i) assert(late(i*10,4)==0);
        for(int i=0;i<=130;++i) assert(late(1000+i*10,4+i)==i); // 1 ms more each time
        assert(late(2310,1)==0&&late(2320,4)==3);
        // A delay that stays becomes the normal one after two windows.
        double by=0; for(int i=233;i<2600;++i) by=late(i*10,54);
        assert(by==0);
    }
    {
        // Every packet 130 ms late for a while, then all caught up: the gaps
        // stay small, a 120 ms queue is 10 ms short.
        const auto silence=[](size_t refill,uint64_t *dry) {
            constexpr int block=256;
            MacAudioRing r; r.enablePriming(true); r.reset(24000,1); r.setTarget(120*48);
            r.setTrimSlack(960); r.setFadeFrames(48); r.setRefill(refill);
            std::array<int16_t,480> packet; packet.fill(9000);
            float out[block],*plane[]={out}; double sent=0,before=0;
            for(double now=0;now<9000;now+=block/48.0)
                for(;;) {
                    const double by=sent<5000||sent>5700?0:std::min(130.0,(sent-5000)*130/300);
                    const double arrives=std::max(before,sent+by);
                    if(arrives>now) { r.pop(plane,block); break; }
                    assert(r.push(packet.data(),480)); before=arrives; sent+=10;
                }
            *dry=r.underruns(); return r.missingFrames()/48.0;
        };
        uint64_t whole_dry=0,short_dry=0;
        const double whole=silence(0,&whole_dry),shorter=silence(60*48,&short_dry);
        assert(whole_dry==1&&short_dry==1);
        assert(whole>120&&shorter<80&&shorter>10);
    }
    {
        // A gap goes on with the sound before it, fades, and joins without a click.
        constexpr size_t block=512; constexpr double w=2*3.14159265358979*220/48000;
        MacAudioRing r; r.enablePriming(true); r.reset(24000,2); r.setTarget(4800); r.setTrimSlack(960); r.setFadeFrames(48);
        r.setRefill(2880); r.setConceal(48000);
        std::vector<float> heard,other; float a[block],b[block],*two[]={a,b}; size_t sent=0;
        const auto send=[&](size_t frames,double loud) {
            for(size_t f=0;f<frames;++f) {
                const int16_t s=int16_t(std::lrint(loud*std::sin(w*double(sent++)))),pair[]={s,int16_t(-s)};
                assert(r.push(pair,1));
            }
        };
        const auto play=[&](size_t blocks) {
            for(size_t i=0;i<blocks;++i) {
                r.pop(two,block); heard.insert(heard.end(),a,a+block); other.insert(other.end(),b,b+block);
                bool quiet=true; for(size_t f=0;f<block;++f) quiet&=a[f]==0;
                assert(quiet||!r.renderedSilence()); // sound must never be flagged as silence
            }
        };
        const auto peak=[&](size_t from,size_t to) { float p=0; for(size_t f=from;f<to;++f) p=std::max(p,std::fabs(heard[f])); return p; };
        const auto smooth=[&](size_t from) { for(size_t f=from+1;f<heard.size();++f) if(std::fabs(heard[f]-heard[f-1])>0.02f) return false; return true; };
        play(2); assert(peak(0,heard.size())==0&&!r.hiddenFrames()); // nothing to fill before the start
        send(9700,16000); play(18); // 9216 frames, the last one leaves 484
        play(1); const size_t dry=1024+9700;
        assert(r.underruns()==1&&r.missingFrames()==28&&r.hiddenFrames()==28);
        play(5); // 53 ms into the gap: still there, on its way out
        assert(peak(dry,dry+1900)>0.45f&&peak(dry+2100,dry+2500)>0.3f&&smooth(1100));
        send(9600,16000); play(8); // back in the middle of the fade
        assert(r.missingFrames()==28+5*block&&r.hiddenFrames()==r.missingFrames()&&smooth(1100));
        assert(peak(heard.size()-480,heard.size())>0.48f);
        for(size_t f=0;f<heard.size();++f) assert(std::fabs(heard[f]+other[f])<1e-4f); // both channels move together
        play(48); const auto hidden=r.hiddenFrames();
        assert(peak(heard.size()-9600,heard.size())==0); // a long gap ends in silence
        assert(hidden-28-5*block==6720&&smooth(1100)); // after 140 ms
        play(4); assert(r.hiddenFrames()==hidden);
        // Silence before the gap stays silence, and so does a cleared queue.
        send(9600,0); play(24); assert(r.underruns()==3&&r.hiddenFrames()==hidden);
        send(9600,16000); play(4); r.clear(); play(8); assert(r.hiddenFrames()==hidden&&peak(heard.size()-7*block,heard.size())==0);
    }
    {
        // 200 ms of a sound, then a gap: what is heard, the gap from 9600 on.
        constexpr size_t block=480,gap=9600;
        const auto heard=[](MacAudioRing &r,auto sound,size_t blocks=40) {
            r.enablePriming(true); r.reset(24000,1); r.setTarget(4800); r.setTrimSlack(960); r.setFadeFrames(48); r.setConceal(48000);
            std::vector<int16_t> pcm(gap); std::vector<float> out(blocks*block); unsigned seed=1;
            for(size_t f=0;f<gap;++f) {
                seed=seed*1664525u+1013904223u;
                pcm[f]=int16_t(sound(f,double(seed>>16)/32768-1));
            }
            assert(r.push(pcm.data(),gap));
            for(size_t i=0;i<blocks;++i) { float *one[]={&out[i*block]}; r.pop(one,block); }
            return out;
        };
        const auto peak=[](const std::vector<float> &v,size_t from,size_t to) { float p=0; for(size_t f=from;f<to;++f) p=std::max(p,std::fabs(v[f])); return p; };
        MacAudioRing r;
        // A shot 40 ms before the gap must not fire again in it.
        auto out=heard(r,[](size_t f,double noise) { return noise*(f>=7200&&f<7680?25000:600); });
        assert(r.hiddenFrames()==6720&&peak(out,gap,out.size())>0.01f&&peak(out,gap,out.size())<0.05f);
        // A sound dying away does not swell again.
        out=heard(r,[](size_t f,double noise) { return noise*20000*std::exp(-double(f)/2000); });
        const auto loudest=[&](size_t from,size_t to) {
            double most=0;
            for(;from+240<=to;from+=48) { double e=0; for(size_t f=from;f<from+240;++f) e+=out[f]*out[f]; most=std::max(most,std::sqrt(e)); }
            return most;
        };
        assert(loudest(gap,out.size())<loudest(gap-480,gap)*1.3);
        // No step into the gap, even where nothing before it matches.
        out=heard(r,[](size_t f,double) { return 16000*std::sin(double(f)*2*3.14159265/16000); });
        for(size_t f=gap-480;f<out.size();++f) assert(std::fabs(out[f]-out[f-1])<0.01f);
        // Cleared inside a gap: none of the old sound gets into the new.
        heard(r,[](size_t,double noise) { return noise*16000; },22); r.clear();
        const std::vector<int16_t> quiet(gap); std::vector<float> after(4*block); assert(r.push(quiet.data(),gap));
        for(size_t i=0;i<4;++i) { float *one[]={&after[i*block]}; r.pop(one,block); }
        assert(r.queued()==gap-4*block&&peak(after,0,after.size())==0);
    }

    MacAudioRing ring;
    ring.reset(8,2);
    const int16_t samples[]={32767,-32768,16384,-16384,8192,-8192,0,0};
    assert(ring.push(samples,4)); assert(ring.queued()==4);
    float left[8]{},right[8]{}; float *planes[]={left,right};
    assert(ring.pop(planes,2)==2);
    assert(left[0]==32767/32768.f&&right[0]==-1.f);
    assert(left[1]==0.5f&&right[1]==-0.5f);
    assert(ring.pop(planes,4)==2); assert(left[0]==0.25f&&right[0]==-0.25f);
    assert(left[2]==0&&right[3]==0);
    // Wrap-around, clear e overflow não alteram as amostras publicadas.
    assert(ring.push(samples,4)); ring.clear(); assert(ring.queued()==0);
    assert(ring.pop(planes,2)==0); assert(ring.push(samples,4));
    assert(!ring.push(samples,9)); assert(ring.queued()==4);
    assert(ring.pop(planes,4)==4); assert(left[0]==32767/32768.f);
    ring.reset(8,2); ring.setTarget(2); assert(ring.push(samples,4));
    assert(ring.pop(planes,2)==2); assert(left[0]==32767/32768.f); // pacote normal acima do alvo não é cortado
    ring.reset(1024,1); ring.setTarget(1024);
    std::thread producer([&] {
        for(int i=0;i<100000;i++) { int16_t n=i%30000; while(!ring.push(&n,1)) std::this_thread::yield(); }
    });
    float output; float *mono[]={&output};
    for(int i=0;i<100000;i++) {
        while(!ring.pop(mono,1)) std::this_thread::yield();
        assert(output==float(i%30000)/32768.f);
    }
    producer.join(); assert(ring.queued()==0);
    // Alvo adaptativo gera reserva real; silêncio de priming não é underrun.
    ring.enablePriming(true); ring.reset(8,1); ring.setTarget(4);
    int16_t refill[4]={8192,8192,8192,8192};
    assert(ring.push(refill,2)); assert(ring.pop(mono,1)==0); assert(output==0); assert(ring.underruns()==0);
    assert(ring.push(refill,2)); assert(ring.pop(mono,1)==1); assert(output==0.25f);
    for(int i=0;i<3;i++) assert(ring.pop(mono,1)==1);
    assert(ring.pop(mono,1)==0); assert(ring.underruns()==1);
    assert(ring.pop(mono,1)==0); assert(ring.underruns()==1);
    ring.setTarget(6); assert(ring.push(refill,4)); assert(ring.pop(mono,1)==0);
    assert(ring.push(refill,2)); assert(ring.pop(mono,1)==1);
    ring.clear(); assert(ring.pop(mono,1)==0); assert(ring.underruns()==1);
    ring.enablePriming(false);
    // Folga tolera pacotes normais e mudanças de alvo, preservando sequência.
    ring.reset(32,1); ring.setTarget(4); ring.setTrimSlack(4);
    int16_t ramp[16]; for(int i=0;i<16;i++) ramp[i]=int16_t(1000+i*100);
    assert(ring.push(ramp,5)); assert(ring.pop(mono,1)==1);
    assert(output==1000/32768.f&&ring.trimmedFrames()==0);
    assert(ring.pop(mono,1)==1); assert(output==1100/32768.f);
    ring.setTarget(2); assert(ring.pop(mono,1)==1);
    assert(output==1200/32768.f&&ring.trimmedFrames()==0);
    ring.clear(); ring.pop(mono,1);
    // Reduzir o alvo não transforma a janela anterior em excesso persistente.
    ring.reset(32,1); ring.setTarget(16); ring.setTrimSlack(4);
    assert(ring.push(ramp,16));
    for(int i=0;i<199;++i) {
        assert(ring.pop(mono,1)==1);
        assert(ring.push(ramp,1));
    }
    ring.setTarget(4);
    assert(ring.pop(mono,1)==1 && ring.trimmedFrames()==0);
    // Corte excepcional mistura as duas posições com coeficientes idênticos.
    ring.reset(96,2); ring.setTarget(4); ring.setTrimSlack(4); ring.setFadeFrames(4);
    int16_t stereo[2*80]{}; for(int i=0;i<16;i++) { stereo[2*i]=int16_t(1000+i*100); stereo[2*i+1]=-stereo[2*i]; }
    // Excesso acima de 8 vezes a folga efetiva (até 8 frames).
    std::copy_n(stereo+24,8,stereo+152);
    assert(ring.push(stereo,4)); assert(ring.pop(planes,4)==4); // fade inicial
    assert(left[0]==1000/32768.f*0.25f&&left[3]==1300/32768.f);
    assert(ring.push(stereo,80)); assert(ring.pop(planes,4)==4);
    assert(ring.trimmedFrames()==76);
    for(int i=0;i<4;i++) {
        float t=float(i+1)/4;
        float expected=(float(stereo[2*i])+(float(stereo[2*(i+76)])-stereo[2*i])*t)/32768.f;
        assert(std::fabs(left[i]-expected)<1e-7f&&right[i]==-left[i]);
    }
    // Crossfade atravessa callbacks menores que 1 ms sem ler slots liberados.
    ring.reset(96,2); ring.setTarget(4); ring.setTrimSlack(4); ring.setFadeFrames(4);
    assert(ring.push(stereo,4)); assert(ring.pop(planes,4)==4);
    assert(ring.push(stereo,80)); assert(ring.pop(planes,2)==2);
    assert(ring.pop(planes,2)==2);
    for(int i=0;i<2;i++) {
        int f=i+2; float t=float(f+1)/4;
        float expected=(float(stereo[2*f])+(float(stereo[2*(f+76)])-stereo[2*f])*t)/32768.f;
        assert(std::fabs(left[i]-expected)<1e-7f&&right[i]==-left[i]);
    }
    // Dry parcial termina em zero; refill começa suave e só conta um evento.
    ring.enablePriming(true); ring.reset(32,2); ring.setTarget(4); ring.setTrimSlack(4); ring.setFadeFrames(4);
    assert(ring.push(stereo,4)); assert(ring.pop(planes,3)==3);
    assert(ring.pop(planes,3)==1); assert(left[0]==0&&right[0]==0);
    assert(ring.underruns()==1&&ring.rebufferEvents()==1);
    assert(ring.pop(planes,3)==0&&ring.underruns()==1);
    assert(ring.push(stereo,4)); assert(ring.pop(planes,4)==4);
    assert(left[0]==1000/32768.f*0.25f&&right[0]==-left[0]);
    // Dry exatamente na fronteira liga o último valor ao silêncio.
    assert(ring.pop(planes,4)==0);
    assert(left[0]==1300/32768.f*0.75f&&left[3]==0&&right[0]==-left[0]);
    ring.enablePriming(false); ring.setFadeFrames(0);
    // Ordem de canais preservada sem supor o layout da fonte.
    ring.reset(8,8); int16_t eight[8]={1,2,3,4,5,6,7,8};
    float values[8]{}; float *eightPlanes[8]; for(int i=0;i<8;i++) eightPlanes[i]=&values[i];
    assert(ring.push(eight,1)); assert(ring.pop(eightPlanes,1)==1);
    for(int i=0;i<8;i++) assert(values[i]==float(i+1)/32768.f);
}
