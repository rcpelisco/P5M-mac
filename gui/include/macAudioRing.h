#pragma once
#include "macAudioConceal.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <climits>
#include <vector>

// SPSC: só consumidor avança read; clear publica um limite de descarte.
class MacAudioRing {
    std::vector<int16_t> data;
    size_t channels = 0, capacity = 0;
    std::atomic<uint64_t> read{0}, write{0}, discard{0};
    std::atomic<size_t> target{0},trimSlack{0};
    size_t windowMin=SIZE_MAX, windowFrames=0, windowTarget=0; // consumer only
    std::atomic<uint64_t> trimmed{0},rebuffered{0};
    std::vector<float> last,crossfade;
    size_t crossfadeRemaining=0;
    size_t fadeFrames=0,fadeInRemaining=0;
    bool silent=true;
    std::atomic<uint64_t> clearVersion{0}, starvation{0};
    uint64_t seenClear=0;
    bool primingEnabled=false,waiting=false,refilling=false;
    std::atomic<size_t> refill{0};
    std::atomic<uint64_t> missing{0},hidden{0};
    MacAudioConceal conceal;
public:
    void reset(size_t frames, size_t count) {
        channels=count; capacity=frames; data.assign(frames*count,0); last.assign(count,0.f);
        trimmed=0; rebuffered=0; missing=0; hidden=0; conceal.reset(0,count); refilling=false; fadeInRemaining=fadeFrames; crossfadeRemaining=0; crossfade.assign(fadeFrames*count,0.f); silent=true;
        read=0; write=0; discard=0; target=frames; windowMin=SIZE_MAX; windowFrames=0; clearVersion=0; starvation=0; seenClear=0; waiting=primingEnabled;
    }
    // Configurar com consumidor parado; espera inicial/rebuffer sem bloquear áudio.
    void enablePriming(bool enabled) { primingEnabled=enabled; waiting=enabled; }
    // Configurar fade com consumidor parado. Slack pode acompanhar alvo sem bloquear.
    void setFadeFrames(size_t frames) { fadeFrames=frames; fadeInRemaining=frames; crossfadeRemaining=0; crossfade.assign(frames*channels,0.f); }
    void setTrimSlack(size_t frames) { trimSlack.store(frames,std::memory_order_relaxed); }
    // P5M: how much to collect before playing on after running dry; 0 for the
    // whole target. Packets that all come 130 ms late empty a 120 ms queue by
    // 10 ms, but waiting for 120 ms again made that 130 ms of silence, thrown
    // away when the late packets caught up. The queue fills up by itself then.
    void setRefill(size_t frames) { refill.store(frames,std::memory_order_relaxed); }
    // P5M: hide the gaps, see macAudioConceal.h. After reset(), consumer stopped.
    void setConceal(size_t rate) { conceal.reset(rate,channels); }
    // Frames the queue was dry for, the start not counted.
    uint64_t missingFrames() const { return missing.load(std::memory_order_relaxed); }
    // How many of those played as sound going on, and not as silence.
    uint64_t hiddenFrames() const { return hidden.load(std::memory_order_relaxed); }
    uint64_t trimmedFrames() const { return trimmed.load(std::memory_order_relaxed); }
    uint64_t rebufferEvents() const { return rebuffered.load(std::memory_order_relaxed); }
    bool renderedSilence() const { return silent; }
    uint64_t underruns() const { return starvation.load(std::memory_order_relaxed); }
    void setTarget(size_t frames) { target.store(std::min(frames,capacity),std::memory_order_relaxed); }
    size_t queued() const {
        auto w=write.load(std::memory_order_acquire),r=read.load(std::memory_order_acquire);
        r=std::max(r,discard.load(std::memory_order_acquire));
        return w>r?size_t(w-r):0;
    }
    void clear() { discard.store(write.load(std::memory_order_acquire),std::memory_order_release); clearVersion.fetch_add(1,std::memory_order_release); }
    bool push(const int16_t *pcm,size_t frames) {
        auto w=write.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
        if(frames>capacity || frames>capacity-(w-r)) return false;
        for(size_t f=0;f<frames;++f) for(size_t c=0;c<channels;++c)
            data[((w+f)%capacity)*channels+c]=pcm[f*channels+c];
        write.store(w+frames,std::memory_order_release); return true;
    }
    size_t pop(float **planes,size_t count) {
        silent=true;
        auto version=clearVersion.load(std::memory_order_acquire);
        if(version!=seenClear) { seenClear=version; windowMin=SIZE_MAX; windowFrames=0; waiting=primingEnabled; refilling=false; fadeInRemaining=fadeFrames; crossfadeRemaining=0; conceal.cancel(); }
        auto r=read.load(std::memory_order_relaxed),w=write.load(std::memory_order_acquire);
        r=std::max(r,discard.load(std::memory_order_acquire));
        // O produtor pode publicar clear depois do snapshot de write.
        w=std::max(w,r);
        const auto goal=target.load(std::memory_order_relaxed);
        // A lower target cannot retroactively turn the old reserve into excess.
        if(goal!=windowTarget) {
            windowTarget=goal; windowMin=SIZE_MAX; windowFrames=0;
        }
        const auto limit=std::max(count,goal);
        const auto slack=std::max(count*2,trimSlack.load(std::memory_order_relaxed));
        const auto oldRead=r;
        size_t cut=0;
        // P5M: cut only the excess that stayed for a whole window (about 1 s,
        // judged by the smallest queue seen in it). The PS5 sends sound in
        // bursts with gaps of up to ~50 ms; cutting each burst's peak back to
        // the target threw away exactly what the next gap needed, and the
        // queue ran dry right after (18/12 session: 7 cuts, 7 gaps). The
        // window still follows a slow clock drift. Far over the target
        // (8x the slack), cut at once as before.
        const size_t q=size_t(w-r);
        windowMin=std::min(windowMin,q);
        windowFrames+=count;
        const size_t windowLen=std::max<size_t>(count*8,trimSlack.load(std::memory_order_relaxed)*50);
        size_t excess=0;
        if(q>limit && q-limit>slack*8)
            excess=q-limit;
        else if(windowFrames>=windowLen) {
            if(windowMin!=SIZE_MAX && windowMin>limit && windowMin-limit>slack/4)
                excess=windowMin-limit;
            windowMin=SIZE_MAX; windowFrames=0;
        }
        if(excess) {
            cut=excess; r+=cut; windowMin=SIZE_MAX; windowFrames=0;
            trimmed.fetch_add(cut,std::memory_order_relaxed);
            crossfadeRemaining=fadeFrames;
            // Guardar a continuação antiga antes de publicar read e liberar esses
            // slots ao produtor; crossfade pode atravessar callbacks pequenos.
            for(size_t f=0;f<crossfadeRemaining;++f) for(size_t c=0;c<channels;++c)
                crossfade[f*channels+c]=f<w-oldRead?float(data[((oldRead+f)%capacity)*channels+c])/32768.f:last[c];

        }
        const auto again=refill.load(std::memory_order_relaxed);
        const auto enough=refilling&&again?std::max(count,std::min(limit,again)):limit;
        bool prefill=primingEnabled&&waiting&&w-r<enough;
        if(waiting&&!prefill) fadeInRemaining=conceal.filling()?0:fadeFrames;
        size_t n=prefill?0:std::min(count,size_t(w-r));
        const bool dry=!prefill&&n<count;
        const bool gap=primingEnabled&&(dry||(prefill&&refilling)),hide=gap&&conceal.enabled();
        if(gap) missing.fetch_add(count-n,std::memory_order_relaxed);
        if(!prefill) waiting=refilling=false;
        size_t fadeOut=hide?0:std::min(fadeFrames,n);
        for(size_t c=0;c<channels;++c) {
            for(size_t f=0;f<n;++f) {
                float value=float(data[((r+f)%capacity)*channels+c])/32768.f;
                if(crossfadeRemaining>f&&fadeFrames) {
                    const auto index=fadeFrames-crossfadeRemaining+f;
                    float before=crossfade[index*channels+c];
                    float t=float(index+1)/float(fadeFrames);
                    value=before+(value-before)*t;
                }
                if(fadeInRemaining>f&&fadeFrames)
                    value*=float(fadeFrames-fadeInRemaining+f+1)/float(fadeFrames);
                if(dry&&fadeOut&&f>=n-fadeOut)
                    value*=float(n-1-f)/float(fadeOut);
                planes[c][f]=value;
            }
            std::fill(planes[c]+n,planes[c]+count,0.f);
            // Se a fila secou exatamente na fronteira, ligar a última amostra
            // ao silêncio na próxima leitura evita um salto DC abrupto.
            if(!n&&!hide&&fadeFrames&&last[c]!=0.f) {
                const auto tail=std::min(count,fadeFrames);
                for(size_t f=0;f<tail;++f) planes[c][f]=last[c]*float(tail-1-f)/float(tail);
                silent=false;
            }
            last[c]=count?planes[c][count-1]:last[c];
        }
        if(conceal.enabled()&&count) {
            const auto filled=conceal.process(planes,n,count,hide);
            hidden.fetch_add(filled,std::memory_order_relaxed);
            if(filled) silent=false;
            for(size_t c=0;c<channels;++c) last[c]=planes[c][count-1];
        }
        if(n) silent=false;
        fadeInRemaining=fadeInRemaining>n?fadeInRemaining-n:0;
        crossfadeRemaining=crossfadeRemaining>n?crossfadeRemaining-n:0;
        if(primingEnabled&&dry) {
            waiting=refilling=true; fadeInRemaining=fadeFrames; crossfadeRemaining=0;
            starvation.fetch_add(1,std::memory_order_relaxed);
            rebuffered.fetch_add(1,std::memory_order_relaxed);
        }
        read.store(r+n,std::memory_order_release); return n;
    }
};
