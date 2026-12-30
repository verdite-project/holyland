// The player menu's picture (ui::Frame) as the game's thread last made it, kept for every picture shown until the
// next: above 60 pictures a second the pictures' thread draws it over each (present_vk.cpp's port_vk_overlay_keep).
// Under video.c's present lock, both threads. No Vulkan here.
//
// A ui::Frame hands its textures over once, and is drawn here any number of times, or none. So uploads wait until they
// are taken, whichever frame brought them, and the textures a frame lets go of (it may have drawn them) are let go of
// only when the next one takes its place.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "../ui/ui_frame.hpp"

class KeptMenu {
public:
    // The picture from now on; nullptr: nothing is drawn
    void keep(const ui::Frame *from) {
        releases_.insert(releases_.end(), frame_.releases.begin(), frame_.releases.end());
        frame_.releases.clear();
        shown_ = from != nullptr;
        if (!shown_) {
            return;
        }
        uploads_.insert(uploads_.end(), from->uploads.begin(), from->uploads.end());
        frame_.width = from->width;
        frame_.height = from->height;
        frame_.vertices = from->vertices; // (into the vectors' own memory: none is made each vblank)
        frame_.indices = from->indices;
        frame_.draws = from->draws;
        frame_.releases = from->releases;
        number_++;
    }

    // The picture to draw, its uploads and releases aside (below), or nullptr
    const ui::Frame *frame() const {
        return shown_ ? &frame_ : nullptr;
    }

    // Which picture it is: another number, other vertices (from 1)
    uint64_t number() const {
        return number_;
    }

    // The textures to make before the picture is drawn, once each
    std::vector<ui::TextureUpload> take_uploads() {
        return std::exchange(uploads_, {});
    }

    // The textures no picture draws from now on, once each (after take_uploads: one may be in both)
    std::vector<ui::TextureId> take_releases() {
        return std::exchange(releases_, {});
    }

private:
    ui::Frame frame_; // (its uploads never set: uploads_)
    bool shown_ = false;
    uint64_t number_ = 0;
    std::vector<ui::TextureUpload> uploads_;
    std::vector<ui::TextureId> releases_;
};
