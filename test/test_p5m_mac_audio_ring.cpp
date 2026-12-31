#include "macAudioReserve.h"
#include "macAudioRing.h"
#include <cassert>
#include <cmath>
#include <thread>
#include <algorithm>
#include <array>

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
