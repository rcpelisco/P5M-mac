#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// P5M: what plays while the sound queue is dry. Late packets leave gaps of
// mostly 20 to 100 ms. Instead of silence, the sound just played goes on, in
// short pieces of itself that fade away. Every piece starts where the recent
// sound looks most like the sound it follows, so the joins do not click.
// Only the consumer touches this, and nothing allocates after reset().
class MacAudioConceal {
    enum class State { Off, Filling, Returning };
    State state=State::Off;
    size_t channels=0,step=1; // step: the search looks at every step-th frame
    size_t length=0,match=0,grain=0,overlap=0,join=0,hold=0,stop=0;
    std::vector<float> history; size_t head=0; // the last output, a circle
    std::vector<float> source,mono,coarse;     // the same, put in order for a gap
    std::vector<double> coarsePower,power;     // running sums, one per step
    std::vector<float> last,offset,frame;
    size_t position=0,old=0,left=0,blend=0,played=0,returned=0,used[16]{},uses=0;
    float level=1,oldLevel=1,alike=0;
    double tail=0;

    static float dot(const float *a,const float *b,size_t n) {
        float s[4]{}; size_t i=0;
        for(;i+4<=n;i+=4) for(size_t k=0;k<4;++k) s[k]+=a[i+k]*b[i+k];
        for(;i<n;++i) s[0]+=a[i]*b[i];
        return s[0]+s[1]+s[2]+s[3];
    }
    float likeness(size_t a,size_t b,size_t n) const {
        const float *x=mono.data()+a,*y=mono.data()+b;
        const float p=dot(x,x,n)*dot(y,y,n);
        return p>1e-20f?dot(x,y,n)/std::sqrt(p):0.f;
    }
    // Of the loudest 5 ms, so that one short knock counts in full.
    double loudness(size_t from,size_t frames) const {
        const size_t part=overlap/step,end=(from+frames)/step; double most=0;
        for(size_t b=from/step;b+part<=end;b+=part) most=std::max(most,power[b+part]-power[b]);
        return most/double(part);
    }
    // Mixing weights that keep the loudness, t going from 0 to 1.
    static void weights(float t,float like,float &in,float &out) {
        const float even=1/std::sqrt(t*t+(1-t)*(1-t)+2*like*t*(1-t));
        in=t*even; out=(1-t)*even;
    }
    // The start whose surroundings look most like those of `at`, at about the
    // loudness from before the gap: a shot just before must not fire again.
    size_t find(size_t at,size_t before,size_t after) {
        const size_t a=(at-before)/step,n=(before+after)/step;
        const double pa=coarsePower[a+n]-coarsePower[a];
        size_t best=before; double top=-1e9;
        for(size_t s=before;s+grain+overlap<=length;s+=step) {
            const size_t b=(s-before)/step;
            const double p=pa*(coarsePower[b+n]-coarsePower[b]);
            double score=p>1e-20?dot(&coarse[a],&coarse[b],n)/std::sqrt(p):0;
            score-=0.2*std::fabs(std::log2((loudness(s,grain+overlap)+1e-12)/tail));
            for(size_t u=0;u<uses;++u) if(s<used[u]+grain/2&&used[u]<s+grain/2) score-=0.3;
            if(score>top) { top=score; best=s; }
        }
        const size_t from=std::max(best,before+step)-step;
        const size_t to=std::min(best+step,length-grain-overlap);
        alike=-2;
        for(size_t s=from;s<=to;++s) {
            const float l=likeness(at-before,s-before,before+after);
            if(l>alike) { alike=l; best=s; }
        }
        alike=std::max(0.f,alike);
        if(uses<std::size(used)) used[uses++]=best;
        return best;
    }
    // It plays on under the start of the next one, which counts as well.
    void piece(size_t from) {
        position=from; left=grain;
        level=float(std::min(1.0,std::sqrt(tail/(loudness(from,grain+overlap)+1e-12))));
    }
    void begin() {
        state=State::Filling; played=returned=uses=blend=0;
        const size_t first=length-head;
        std::copy_n(history.data()+head*channels,first*channels,source.data());
        std::copy_n(history.data(),head*channels,source.data()+first*channels);
        for(size_t b=0;b<length/step;++b) {
            float sum=0; double all=0;
            for(size_t f=b*step;f<(b+1)*step;++f) {
                float m=0;
                for(size_t c=0;c<channels;++c) {
                    const float v=source[f*channels+c];
                    m+=c&1?v*0.7f:v; all+=double(v)*v; // uneven: opposite channels must not cancel
                }
                mono[f]=m; sum+=m;
            }
            coarse[b]=sum;
            coarsePower[b+1]=coarsePower[b]+double(sum)*sum; power[b+1]=power[b]+all;
        }
        tail=loudness(length-overlap*2,overlap*2);
        if(tail<1e-9*double(step*channels)) { played=stop; return; } // silence goes on as silence
        piece(find(length,match,0));
        for(size_t c=0;c<channels;++c)
            offset[c]=last[c]-source[(position-1)*channels+c]*level;
    }
    void next() {
        if(played>=stop) { std::fill(frame.begin(),frame.end(),0.f); return; }
        if(!left) {
            old=position; oldLevel=level; blend=overlap;
            piece(find(old,match/2,match/2));
        }
        float now=level,then=0;
        if(blend) {
            float in,out; weights(float(overlap-blend+1)/float(overlap+1),alike,in,out);
            now*=in; then=oldLevel*out;
        }
        float gain=1;
        if(played>hold) { const float t=float(played-hold)/float(stop-hold); gain=1-t*t*(3-2*t); }
        const float shift=played<join?1-float(played)/float(join):0;
        for(size_t c=0;c<channels;++c) {
            float v=source[position*channels+c]*now+offset[c]*shift;
            if(blend) v+=source[old*channels+c]*then;
            frame[c]=v*gain;
        }
        ++position; --left; ++played;
        if(blend) { ++old; --blend; }
    }
    void record(float **planes,size_t from,size_t to) {
        for(size_t f=from;f<to;++f) {
            for(size_t c=0;c<channels;++c) last[c]=history[head*channels+c]=planes[c][f];
            if(++head==length) head=0;
        }
    }
public:
    // Call with the consumer stopped. Rate 0 turns it off.
    void reset(size_t rate,size_t count) {
        state=State::Off; channels=rate?count:0; if(!channels) return;
        step=std::max<size_t>(1,rate/12000);
        const auto ms=[&](size_t t) { return std::max(step*2,rate*t/1000/step*step); };
        length=ms(100); match=ms(8); grain=ms(15); overlap=ms(5); join=ms(2); hold=ms(40); stop=ms(140);
        history.assign(length*channels,0.f); source=history; head=0;
        mono.assign(length,0.f); coarse.assign(length/step,0.f);
        coarsePower.assign(length/step+1,0.0); power=coarsePower;
        last.assign(channels,0.f); offset=last; frame=last;
    }
    bool enabled() const { return channels; }
    bool filling() const { return state==State::Filling; }
    void cancel() { state=State::Off; }
    // planes hold n frames from the queue; with `gap` the rest is filled in.
    // Returns how many of those are sound and not silence.
    size_t process(float **planes,size_t n,size_t count,bool gap) {
        if(n&&state==State::Filling) state=State::Returning;
        for(size_t f=0;f<n&&state==State::Returning;++f) {
            next();
            float in,out; weights(float(++returned)/float(overlap),0,in,out);
            for(size_t c=0;c<channels;++c) planes[c][f]=planes[c][f]*in+frame[c]*out;
            if(returned>=overlap) state=State::Off;
        }
        record(planes,0,n);
        size_t filled=0;
        if(gap&&n<count) {
            if(state!=State::Filling) begin();
            for(size_t f=n;f<count;++f) {
                filled+=played<stop; next();
                for(size_t c=0;c<channels;++c) planes[c][f]=frame[c];
            }
        }
        record(planes,n,count);
        return filled;
    }
};
