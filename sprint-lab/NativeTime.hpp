// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace native {
constexpr double interval = 1.0/60.0;
constexpr unsigned samples = 36;
constexpr double span = (samples - 1)*interval;

// The normal sprint spring clears velocity at every substep. Its displacement
// is gap * k * d^2. For a held body-relative angle we want gap * k * d/60.
// Give this call only sqrt(d/60), so it still applies its own k and target.
// Leave long frames to the original substep loop. Never accrue unused time.
inline float springSeconds(float d, double k) noexcept {
    if (!(d >= .001f && d < interval && k > 0.0 && k <= 3600.0)) return d;
    return static_cast<float>(std::sqrt(double(d)*interval));
}

struct Vector { double x, y; };
inline double length(Vector v) noexcept { return std::sqrt(v.x*v.x+v.y*v.y); }
struct Identity {
    uintptr_t actor, session, movement, ring;
    unsigned mode, focus;
    bool operator==(const Identity&) const = default;
};

// The game's velocity ring stores 36 updates, even when its consumer asks
// for 0.6 s. Sample a private copy on the 60 Hz time grid. Neither the
// native ring nor the velocity of any actor is ever written here.
class History {
    struct Entry {Vector v; double dt;};
    static constexpr unsigned capacity=640;  // > 35 / 60 seconds at 1 kHz
    std::array<Entry,capacity> data{};
    Identity owner{};
    unsigned count{},next{},lastSlot{};
    double stamp{};
    const Entry& at(unsigned age) const noexcept {
        return data[(next+capacity-1-age)%capacity];
    }
public:
    void clear() noexcept { count=next=0; }
    unsigned size() const noexcept { return count; }
    bool push(Identity id, unsigned slot, double when, double dt, Vector v) noexcept {
        if (!(slot<samples && std::isfinite(when) && dt>=.001 && dt<=.05 &&
              v.x*v.x+v.y*v.y<=3000.*3000.)) {clear(); return false;}
        // Only the last ring write of this same local player is consumed.
        // Game timestamps are floats. Use them for continuity checks, never
        // as a substitute for the actor's simulation delta.
        if (count && (id!=owner || (slot+1)%samples!=lastSlot || when<stamp ||
                      std::abs((when-stamp)-dt)>.005))
            clear();
        data[next]={v,dt};
        next=(next+1)%capacity;
        if(count<capacity) ++count;
        lastSlot=slot; stamp=when; owner=id;
        return true;
    }
    // Verify that the engine actually used our last 36 raw vectors. This
    // also rejects other history branches, missing writes or a slower ring.
    // During warm-up use only the history already observed. The window
    // grows continuously from the native span to 35 simulation intervals.
    bool resample(Vector original, Vector& result, double& covered) const noexcept {
        if(count<=samples) return false;
        Vector mean{};
        double rawSpan=0;
        for(unsigned i=0;i<samples;++i){
            const auto& e=at(i);
            mean.x+=e.v.x; mean.y+=e.v.y;
            if(i+1<samples) rawSpan+=e.dt;
        }
        if(!(rawSpan<span-.001 && std::abs(mean.x/samples-original.x)<.02 &&
             std::abs(mean.y/samples-original.y)<.02)) return false;
        double window=rawSpan;
        for(unsigned i=samples-1;i+1<count && window<span;++i) window+=at(i).dt;
        covered=std::min(span,window);
        if (covered<=rawSpan) return false;
        unsigned j=0;
        double time=0;
        Vector sum{};
        for(unsigned n=0;n<samples;++n){
            const double target=covered*n/(samples-1);
            while(j+2<count && time+at(j).dt<target) {time+=at(j).dt; ++j;}
            const auto& first=at(j);
            const auto& second=at(j+1);
            const double w=std::clamp((target-time)/first.dt,0.,1.);
            sum.x+=first.v.x+(second.v.x-first.v.x)*w;
            sum.y+=first.v.y+(second.v.y-first.v.y)*w;
        }
        result={sum.x/samples,sum.y/samples};
        return true;
    }
};
} // namespace native
