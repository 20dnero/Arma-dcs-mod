#pragma once
// Local display feedback only. No camera, target, or weapon state is changed.
#include <algorithm>
#include <array>
#include <cstdint>

namespace canopy {
struct ReticleFeedback {
    bool active = false;
    double started = 0;
    void confirm(double now) {
        if (!active) { active = true; started = now; }
    }
    void clear() { active = false; started = 0; }
    int step(double now) const {
        if (!active) return 0;
        // Twelve discrete drawing updates over 180 ms; repeated button polls
        // cannot restart the animation.
        return int(std::clamp((now - started) / .18, 0., 1.) * 12 + .000001);
    }
};

struct ReticleBinding {
    enum class Event { None, Bound, Press };
    int button = -1; // zero-based DirectInput index; -1 is unbound
    bool learning = false;
    bool haveSample = false;
    std::array<bool, 128> down{};

    void setButton(int index) { button = index >= 0 && index < 128 ? index : -1; }
    void learn() { learning = true; haveSample = false; }
    void cancel() { learning = false; haveSample = false; }
    Event sample(const uint8_t* buttons) {
        if (!buttons) { haveSample = false; return Event::None; }
        int rising = -1, count = 0;
        bool pressed = false;
        for (int i = 0; i < 128; ++i) {
            bool next = (buttons[i] & 0x80) != 0;
            if (haveSample && next && !down[i]) {
                rising = i;
                ++count;
                if (i == button) pressed = true;
            }
            down[i] = next;
        }
        haveSample = true;
        if (learning) {
            if (count != 1) return Event::None;
            button = rising;
            learning = false;
            return Event::Bound; // learning must never confirm the reticle
        }
        return pressed ? Event::Press : Event::None;
    }
};
}
