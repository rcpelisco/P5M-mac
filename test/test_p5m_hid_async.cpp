// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#include <algorithm>
#include <cmath>
#include <macHidAsyncReports.h>
#include <macHapticsFlow.h>
#include <macRunLoopWait.h>
#include <cstdio>

#define CHECK(condition) do { if(!(condition)) { std::fprintf(stderr, "HID async assertion failed on line %d\n", __LINE__); return 1; } } while(0)
int main()
{
    {
        // No controller: nothing on the run loop. The wait must sleep to the
        // deadline, not spin (it burned 12 minutes of CPU in a real session).
        const auto wall = [] { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); };
        const uint64_t begin = wall(), cpu = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
        for(int i = 0; i < 20; i++)
            p5m::runLoopWaitUntil(wall() + 10'000'000, wall);
        CHECK(wall() - begin >= 200'000'000);
        CHECK(clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) - cpu < 50'000'000);
        // Something scheduled: served on time, and the wait goes on.
        int served = 0;
        CFRunLoopTimerContext context = { 0, &served, nullptr, nullptr, nullptr };
        CFRunLoopTimerRef timer = CFRunLoopTimerCreate(nullptr, CFAbsoluteTimeGetCurrent() + 0.005, 0.005, 0, 0,
            [](CFRunLoopTimerRef, void *info) { ++*static_cast<int *>(info); }, &context);
        CFRunLoopAddTimer(CFRunLoopGetCurrent(), timer, kCFRunLoopDefaultMode);
        const uint64_t from = wall();
        p5m::runLoopWaitUntil(from + 50'000'000, wall);
        CHECK(wall() - from >= 50'000'000 && served >= 3);
        CFRunLoopTimerInvalidate(timer);
        CFRelease(timer);
    }
    {
        MacHidAsyncReports<1, 142> link;
        auto *first = link.acquire(0);
        uint64_t now = 100;
        auto clock = [&] { return now; };
        unsigned calls = 0;
        CHECK(link.waitForSlot(110, clock, [&](uint64_t remaining) {
            ++calls;
            now += 2;
            if(remaining == 8) link.complete(*first, now, true);
            return true;
        }));
        CHECK(calls == 2 && now == 104 && !link.inFlight());
        CHECK(link.acquire(now));
        CHECK(!link.waitForSlot(110, clock, [&](uint64_t remaining) {
            now += remaining;
            return true;
        }));
        CHECK(now == 110 && link.inFlight() == 1);
        CHECK(!link.waitForSlot(120, clock, [](uint64_t) { return false; }));
    }
    {
        // A lower limit holds back sends, and freeing a slot lets one through.
        MacHidAsyncReports<4, 142> link;
        link.limit = 2;
        auto *a = link.acquire(0);
        CHECK(a && link.acquire(0) && !link.acquire(0) && link.inFlight() == 2);
        link.complete(*a, 5, true);
        CHECK(link.waitForSlot(10, [] { return uint64_t(6); }, [](uint64_t) { return false; }));
        CHECK(link.acquire(6) && !link.acquire(6));
    }
    {
        using p5m::haptics::LinkFlow;
        LinkFlow flow;
        CHECK(!flow.busy() && flow.ceiling() == LinkFlow::CEILING_FREE);
        flow.tick(true);
        CHECK(flow.busy() && flow.ceiling() == LinkFlow::CEILING_BUSY);
        for(int i = 0; i < LinkFlow::BUSY_HOLD - 1; i++)
            flow.tick(false);
        CHECK(flow.busy());
        flow.tick(false);
        CHECK(!flow.busy() && flow.ceiling() == LinkFlow::CEILING_FREE);
        CHECK(LinkFlow::CEILING_BUSY % 2 == 0 && LinkFlow::CEILING_FREE % 2 == 0); // stereo pairs
        // The block that stops the coil is never skipped, nor silence on a free link.
        CHECK(!LinkFlow::skipSilence(0, 4) && !LinkFlow::skipSilence(1, 4));
        CHECK(!LinkFlow::skipSilence(5, 1) && LinkFlow::skipSilence(2, 2));
        // Strength: untouched at the console's level; otherwise stronger, in
        // order, symmetric and never past full scale.
        using namespace p5m::haptics;
        for(int level = 0; level <= 2; level++)
        {
            const float boost = strengthBoost(level);
            float last = -1.0f;
            for(int i = 0; i <= 1000; i++)
            {
                const float v = i / 1000.0f, out = boosted(v, boost);
                CHECK(level > 0 || out == v);
                CHECK(out >= v - 1e-6f && out <= 1.0f && out >= last && boosted(-v, boost) == -out);
                CHECK(i == 0 || out - last < 0.0025f); // no step at the knee
                last = out;
            }
            CHECK(std::fabs(boosted(0.1f, boost) - 0.1f * boost) < 1e-6f);
        }
        CHECK(strengthBoost(1) < strengthBoost(2));
        // A pair needs a link that is behind and a whole second block waiting.
        CHECK(!LinkFlow::pair(64, 64, 0) && !LinkFlow::pair(128, 64, 1));
        CHECK(!LinkFlow::pair(62, 64, 3) && LinkFlow::pair(64, 64, 2));
    }
    {
        // A sustained vibration on a link that takes 15.2 ms per report.
        using p5m::haptics::LinkFlow;
        const auto lost = [](bool pairs) {
            double link_free = 0, now = 0, arrived = 0, sent = 0, dropped = 0, done[4] = {};
            LinkFlow flow;
            const auto on_the_way = [&] { return std::size_t(std::count_if(done, done + 4, [&](double t) { return t > now; })); };
            while(now < 10000) {
                now += 10.672;
                flow.tick(on_the_way() == 4);
                if(on_the_way() == 4)
                    now = *std::min_element(done, done + 4);
                arrived = std::floor(now * 6) ;
                double queued = arrived - sent - dropped;
                if(queued > flow.ceiling()) { dropped += queued - flow.ceiling(); queued = flow.ceiling(); }
                if(queued < 64) continue;
                const bool two = pairs && LinkFlow::pair(std::size_t(queued - 64), 64, on_the_way());
                link_free = std::max(link_free, now) + 15.2;
                *std::min_element(done, done + 4) = link_free;
                sent += two ? 128 : 64;
                if(two) now += 10.672;
            }
            return dropped / arrived;
        };
        CHECK(lost(false) > 0.2 && lost(true) < 0.01);
    }
    using Pool = MacHidAsyncReports<4, 142>;
    auto pool = std::make_unique<Pool>();
    auto *a = pool->acquire(10), *b = pool->acquire(20), *c = pool->acquire(30), *d = pool->acquire(40);
    CHECK(a && b && c && d);
    a->report.fill(11); b->report.fill(22); c->report.fill(33); d->report.fill(44);
    CHECK(pool->acquire(50) == nullptr);
    // O segundo envio termina antes do primeiro: só o seu slot pode ser usado.
    pool->complete(*b, 60, true);
    auto *next = pool->acquire(70);
    CHECK(next == b);
    next->report.fill(55);
    CHECK(a->report[100] == 11 && c->report[100] == 33 && d->report[100] == 44);
    CHECK(pool->inFlight() == 4);
    // Recusa imediata libera somente o slot correspondente.
    pool->submissionFailed(*next);
    CHECK(pool->inFlight() == 3 && pool->failed == 1);
    CHECK(pool->acquire(80) == b);
    pool->complete(*a, 90, true);
    pool->complete(*d, 100, false);
    pool->complete(*c, 110, true);
    pool->complete(*b, 120, true);
    CHECK(pool->inFlight() == 0 && pool->failed == 2 && pool->done == 5);
    // Callback repetido não provoca underflow nem altera as estatísticas.
    pool->complete(*b, 130, true);
    CHECK(pool->inFlight() == 0 && pool->done == 5);
    CHECK(!Pool::retainIfPending(pool) && pool);
    // Simula prazo esgotado no teardown, sem liberar callback/report pendente.
    auto *pending = pool->acquire(140);
    pending->report.fill(66);
    auto *retained = pool.get();
    CHECK(Pool::retainIfPending(pool) && !pool);
    CHECK(pending->report[100] == 66);
    pending->owner->complete(*pending, 150, true);
    CHECK(retained->inFlight() == 0);
    // O teste recupera a retenção; produção conserva-a até a saída do processo.
    delete retained;
    std::puts("HID async: out-of-order callbacks, immediate errors and pending teardown passed");
}
