// The player menu's kept picture (port/platform/kept_menu.hpp): drawn many times or never, each texture is made once,
// and let go of only when no picture that draws it is left
#include "kept_menu.hpp"

#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

ui::Frame frame_drawing(ui::TextureId texture) {
    ui::Frame f;
    f.width = 640;
    f.height = 480;
    f.vertices.resize(3);
    f.indices = {0, 1, 2};
    ui::Draw draw = {};
    draw.index_count = 3;
    draw.texture = texture;
    f.draws.push_back(draw);
    return f;
}

ui::TextureUpload upload_of(ui::TextureId id) {
    ui::TextureUpload u;
    u.id = id;
    u.width = u.height = 1;
    u.rgba.assign(4, 255);
    return u;
}

void nothing_kept() {
    KeptMenu kept;
    CHECK(kept.frame() == nullptr);
    kept.keep(nullptr);
    CHECK(kept.frame() == nullptr);
    CHECK(kept.take_uploads().empty() && kept.take_releases().empty());
}

void uploads_are_taken_once() {
    KeptMenu kept;
    ui::Frame f = frame_drawing(1);
    f.uploads.push_back(upload_of(1));
    kept.keep(&f);
    CHECK(kept.take_uploads().size() == 1);
    CHECK(kept.take_uploads().empty()); // (the same picture drawn again)
    CHECK(kept.frame() != nullptr && kept.frame()->draws.size() == 1);
}

// Two frames kept with no picture shown between them: the first's texture is still made
void uploads_wait_for_a_picture() {
    KeptMenu kept;
    ui::Frame first = frame_drawing(1), second = frame_drawing(1);
    first.uploads.push_back(upload_of(1));
    second.uploads.push_back(upload_of(2));
    kept.keep(&first);
    kept.keep(&second);
    auto uploads = kept.take_uploads();
    CHECK(uploads.size() == 2 && uploads[0].id == 1 && uploads[1].id == 2);
}

// A frame may draw a texture it lets go of: it stays while that frame is drawn again
void releases_wait_for_the_next_frame() {
    KeptMenu kept;
    ui::Frame f = frame_drawing(1), next = frame_drawing(2);
    f.releases.push_back(1);
    kept.keep(&f);
    CHECK(kept.take_releases().empty());
    kept.keep(&next);
    auto releases = kept.take_releases();
    CHECK(releases.size() == 1 && releases[0] == 1);
    CHECK(kept.take_releases().empty());
}

// The menu closed, then closed still: the last frame's textures are let go of, once
void releases_go_when_hidden() {
    KeptMenu kept;
    ui::Frame f = frame_drawing(1);
    f.releases.push_back(1);
    kept.keep(&f);
    kept.keep(nullptr);
    CHECK(kept.frame() == nullptr);
    CHECK(kept.take_releases().size() == 1);
    kept.keep(nullptr);
    CHECK(kept.take_releases().empty());
}

void each_frame_has_its_number() {
    KeptMenu kept;
    ui::Frame f = frame_drawing(1);
    kept.keep(&f);
    uint64_t first = kept.number();
    CHECK(first != 0);
    kept.keep(nullptr);
    kept.keep(&f);
    CHECK(kept.number() != first);
}

} // namespace

int main() {
    nothing_kept();
    uploads_are_taken_once();
    uploads_wait_for_a_picture();
    releases_wait_for_the_next_frame();
    releases_go_when_hidden();
    each_frame_has_its_number();
    if (failures == 0) {
        std::printf("kept menu: ok\n");
    }
    return failures != 0;
}
