#include "performance.hpp"
#include <cassert>
#include <cstdio>

int main() {
    bench::PerfMailbox port{};
    bench::Performance perf(port);
    uint32_t now = 0xfffffff0u;
    auto scan = [&](uint32_t work, uint32_t gap, uint32_t drain) {
        perf.begin(now);
        perf.startAdc(now + drain);
        perf.end(now + work);
        now += gap;
    };
    scan(1000, 1000, 20); // timer wraps during this scan
    assert(port.signature == bench::PerfMailbox::version && port.latest == 0);
    scan(6000, 6100, 100);
    for (int i = 0; i < 993; ++i) scan(250, 1000, 10);
    assert(port.latest == 0);
    scan(300, 1000, 50);
    const auto& first = port.slots[0].data;
    assert(port.latest == 1 && port.slots[0].serial == 1);
    assert(first.scans == 995 && first.elapsed == 1000100 && first.busy == 255250);
    assert(first.maxWork == 6000 && first.overBudget == 1);
    assert(first.maxLoopGap == 6100 && first.maxAdcGap == 6010 && first.gapsOver5ms == 1);
    assert(perf.data.scans == 1 && perf.data.maxAdcGap == 1040 && perf.data.busy == 300);
    for (int i = 0; i < 64000; ++i) scan(300, 1000, 50);
    assert(port.latest == 65 && port.slots[0].serial == 65 && port.slots[1].serial == 2);
    assert(first.maxWork == 300 && first.busy == 300000 && first.overBudget == 0);
    assert(first.maxAdcGap == 1000 && first.gapsOver5ms == 0);
    puts("Performance timing, wrap and publication passed");
}
