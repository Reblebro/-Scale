#include "../src/vr-swapchain.hpp"
#include <cassert>
#include <iostream>

namespace {
struct Mock {
    scalevr::StereoImages images;
    std::array<bool, 2> available{true, true}, owned{}, waited{};
    std::array<unsigned, 2> acquires{}, waits{}, releases{};
    unsigned draws{};
    bool render() {
        return images.render(13'888'889,
            [&](std::size_t eye) {
                assert(!owned[eye]);
                owned[eye] = true;
                return 8 * ++acquires[eye] + eye;
            },
            [&](std::size_t eye, std::int64_t timeout) {
                assert(timeout == 1'388'888);
                return wait(eye);
            },
            [&](std::size_t eye) { release(eye); },
            [&](const std::array<std::uint32_t, 2>& indices) {
                for (std::size_t i = 0; i < 2; ++i) {
                    assert(owned[i] && waited[i]);
                    assert(indices[i] == 8 * acquires[i] + i);
                }
                ++draws;
            });
    }
    void idleFrame() {
        images.recycle(
            [&](std::size_t eye, std::int64_t timeout) {
                assert(timeout == 0);
                return wait(eye);
            },
            [&](std::size_t eye) { release(eye); });
    }
private:
    bool wait(std::size_t eye) {
        assert(owned[eye] && !waited[eye]);
        ++waits[eye];
        return waited[eye] = available[eye];
    }
    void release(std::size_t eye) {
        assert(owned[eye] && waited[eye]);
        owned[eye] = waited[eye] = false;
        ++releases[eye];
    }
};
}

int main() {
    using scalevr::StereoImages;
    static_assert(StereoImages::waitPerEye(-10) == 0);
    static_assert(StereoImages::waitPerEye(0) == 0);
    static_assert(StereoImages::waitPerEye(13'888'889) == 1'388'888);
    static_assert(StereoImages::waitPerEye(11'111'111) == 1'111'111);
    static_assert(StereoImages::waitPerEye(50'000'000) == 1'500'000);
    {
        Mock m;
        m.idleFrame();
        assert(m.acquires[0] == 0 && m.acquires[1] == 0);
        assert(m.render() && m.render());
        assert(m.draws == 2 && m.releases[0] == 2 && m.releases[1] == 2);
    }
    for (std::size_t delayed = 0; delayed < 2; ++delayed) {
        Mock m;
        m.available[delayed] = false;
        for (int frame = 0; frame < 8; ++frame) assert(!m.render());
        assert(m.draws == 0 && m.releases[0] == 0 && m.releases[1] == 0);
        assert(m.acquires[0] == 1 && m.acquires[1] == 1);
        assert(m.waits[delayed] == 8 && m.waits[1-delayed] == 1);
        m.available[delayed] = true;
        assert(m.render() && m.draws == 1);
        assert(m.acquires[0] == 1 && m.acquires[1] == 1);
        assert(m.releases[0] == 1 && m.releases[1] == 1);
    }
    {
        Mock m;
        m.available = {false, false};
        assert(!m.render());
        m.idleFrame(); // twice late, no drawing or releases
        assert(m.owned[0] && m.owned[1] && m.draws == 0);
        m.available[0] = true;
        m.idleFrame();
        assert(!m.owned[0] && m.owned[1] && m.waits[0] == 3);
        m.available[1] = true;
        m.idleFrame();
        assert(!m.owned[0] && !m.owned[1] && m.draws == 0);
        assert(m.render() && m.draws == 1);
        assert(m.acquires[0] == 2 && m.acquires[1] == 2);
    }
    std::cout << "PASS complete pairs, either-eye stalls, no double acquisition, "
                 "non-blocking recycling, and frame-budget bounds\n";
}
