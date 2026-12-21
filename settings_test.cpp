#include "duel_chain_default.h"
#include "duel_timer_alert.h"
#include <cassert>
#include <cstdio>

int main() {
    for (int flags = 0; flags < 4; ++flags) {
        const auto mode = ygo::ResolveDuelStartChainMode(flags & 1, flags & 2);
        assert(!mode.ignore_chain);
        assert(mode.chain_when_avail == bool(flags & 1));
        assert(mode.always_chain == (flags == 2));
    }
    using T = ygo::TimerAlert;
    T::Cfg() = ygo::TimerAlertConfig{};
    T::Reset();
    T::OnServerTime(1, 10);
    assert(!T::Poll(true, true).visible);
    T::OnServerTime(0, 45);
    assert(!T::Poll(true, true).visible);
    T::OnServerTime(0, 26);
    auto v = T::Poll(true, true);
    assert(v.visible && v.entered && v.left == 26 && v.speak_left == 26);
    assert(T::Poll(true, true).speak_left == -1);
    T::OnServerTime(0, 28);
    v = T::Poll(true, true);
    assert(v.resync && v.left == 28 && v.speak_left == -1);
    T::OnServerTime(0, 27);
    assert(T::Poll(true, true).speak_left == 27);
    T::OnResponseSent();
    assert(!T::Poll(true, true).visible);
    T::Cfg().voice = 0;
    T::OnServerTime(0, 10);
    v = T::Poll(true, true);
    assert(v.visible && v.speak_left == -1);
    std::puts("PASS: 4 chain combinations, 8 timer checks");
}
