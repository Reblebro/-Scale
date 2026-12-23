#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace scalevr {
// One acquired image per eye. A timeout is not a successful wait and
// does not give the application permission to draw or release that image.
class StereoImages {
    enum class State { empty, acquired, writable };
    struct Image { State state{}; std::uint32_t index{}; };
    std::array<Image, 2> images_{};

public:
    static constexpr std::int64_t waitPerEye(std::int64_t periodNs) {
        return std::clamp<std::int64_t>(periodNs / 10, 0, 1'500'000);
    }

    template<class Acquire, class Wait, class Release, class Render>
    bool render(std::int64_t periodNs, Acquire acquire, Wait wait,
                Release release, Render draw) {
        std::array<std::uint32_t, 2> indices{};
        bool ready = true;
        for (std::size_t eye = 0; eye < images_.size(); ++eye) {
            auto& image = images_[eye];
            if (image.state == State::empty) {
                image.index = acquire(eye);
                image.state = State::acquired;
            }
            if (image.state == State::acquired && wait(eye, waitPerEye(periodNs)))
                image.state = State::writable;
            indices[eye] = image.index;
            ready &= image.state == State::writable;
        }
        if (!ready) return false;
        // If draw throws, keep ownership for fail-closed teardown. A GPU
        // failure may leave queued work; it is not safe to release blindly.
        draw(indices);
        discardWritable(release);
        return true;
    }

    template<class Wait, class Release>
    void recycle(Wait wait, Release release) {
        // A no-render frame must not acquire an image. Retire any prior image
        // that has become available, without blocking waiting for it.
        for (std::size_t eye = 0; eye < images_.size(); ++eye) {
            auto& image = images_[eye];
            if (image.state == State::acquired && wait(eye, 0))
                image.state = State::writable;
        }
        discardWritable(release);
    }

private:
    template<class Release>
    void discardWritable(Release release) {
        for (std::size_t eye = 0; eye < images_.size(); ++eye) {
            auto& image = images_[eye];
            if (image.state == State::writable) {
                release(eye);
                image.state = State::empty;
            }
        }
    }
};
} // namespace scalevr
