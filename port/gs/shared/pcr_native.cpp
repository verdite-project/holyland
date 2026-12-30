// The PC renderer's native draws (pcr_native.h)
#include "pcr_native.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <unordered_map>
#include <span>
#include <vector>

#include "../../render/part_moves.hpp"
#include "../../render/pass_draw.hpp"
#include "../../render/render_internal.hpp"
#include "../../render/ripple.hpp"
#include "../../render/blended_cover.hpp"
#include "../../render/vu1_record.hpp"

extern "C" {
#include "port/host.h"
}

using namespace Vulkan;

namespace pcr {

namespace {

// A buffer the CPU writes and the GPU reads, in units: filled from the front, replaced when full (what a draw reads
// is never written again)
struct GpuList {
    BufferHandle buffer;
    uint8_t *map = nullptr;
    uint32_t used = 0, room = 0, unit = 0;
};

constexpr uint32_t ARENA_FIRST = 1u << 19, ARENA_MOST = 1u << 22; // (vertices: 32 MB, at most 256 MB)
constexpr uint32_t TRIANGLES_FIRST = 1u << 16;
constexpr uint32_t RECORDS_ROOM = 4096;
constexpr uint32_t VERTEX_BYTES = 16 * 4; // (program 0x000's: four qwords, rd_vertex_words)

} // namespace

class NativeDraws::Impl {
public:
    explicit Impl(Device &device) : device_(device) {}

    ~Impl() {
        for (GpuList *l : {&arena_, &triangles_, &records_, &records_280_, &records_ripple_, &kicked_}) {
            if (l->buffer && l->map) {
                device_.unmap_host_buffer(*l->buffer, MEMORY_ACCESS_WRITE_BIT);
            }
        }
    }

    void met(uint64_t value, GifFrontEnd &front, NativeSink &canvas) {
        switch (RD_ND_COMMAND(value)) {
        case RD_ND_DRAW:
            draw(value, front, canvas);
            break;
        case RD_ND_FRAME:
            rd_consumer_frame(value);
            parts_.frame(uint32_t(value) & 0xFFFFFF, walk_);
            passes_.frame(uint32_t(value) & 0xFFFFFF, walk_);
            if (walk_ != PartWalk::picture) {
                shown_kept_ = false; // (a new frame: its first picture between keeps the frame shown again, 0xF2)
            }
            break;
        default:
            break; // (READS_SHOWN: frame_interp.c's)
        }
    }

    void frame_mark(uint64_t value) {
        parts_.mark(value);
        if ((uint32_t(value >> 32) & 0xFF) == 0xF2) {
            // (frame_interp.c: the frame shown kept for the pictures between, read by the frame shown before's pass)
            shown_kept_ = true;
            shown_kept_fbp_ = uint32_t(value) & 0x1FF;
        }
    }

    void set_picture(const GsnInterpPicture *picture) {
        walk_ = picture ? PartWalk::picture : (frame_kept_ ? PartWalk::frame_kept : PartWalk::frame);
        picture_u_ = picture ? 1.0f - picture->t : 0.0f;
        picture_t_ = picture ? picture->t : 1.0f;
        moved_on_cpu_ = picture ? false : moved_on_cpu_; // (asked after the walk's end)
    }

    void begin_frame_kept() {
        frame_kept_ = true;
        trail_paired_ = false;
        trail_moves_.clear();
        if (walk_ != PartWalk::picture) {
            walk_ = PartWalk::frame_kept;
        }
    }

    void end_frame_kept() {
        frame_kept_ = false;
        if (walk_ != PartWalk::picture) {
            walk_ = PartWalk::frame;
        }
    }

    bool trail_paired() const {
        return trail_paired_;
    }

    std::vector<GsnInterpMove> take_trail_moves() {
        return std::move(trail_moves_);
    }

    bool moved_on_cpu() const {
        return moved_on_cpu_;
    }

    NativeCounts counts() const {
        NativeCounts c = counts_;
        c.moved_models = parts_.moved_models();
        c.paired_strips = parts_.paired_strips();
        return c;
    }

    NativeCounts counts_;

private:
    // A draw of the mirror image cut at the water (port_reflection_clip(), on by default): the plane its record carries
    // to the shaders (vu1_mirror_plane), else 0s, nothing cut
    static void mirror_cut(float clip[4], const RdCamera &cam) {
        if (!port_reflection_clip() || !vu1_mirror_plane(cam, clip)) {
            memset(clip, 0, 16);
        }
    }

    // A move on a draw's record (the frame's walk's is none: its place kept for the next frame's pictures)
    static void apply_move(Vu1Record &k, const PartMove &m) {
        k.info[3] |= m.flags;
        memcpy(k.obj, m.obj, sizeof(k.obj));
        k.bt = m.model;
    }

    static void apply_move(Vu1Record280 &k, const PartMove &m) {
        k.info[1] = (k.info[1] & VU1_AS_KICKED) | m.flags;
        k.bt[0] = m.model;
        k.bt[1] = m.parent;
    }

    // A draw's record with its move in a list. In the frame's walk kept, twice: the frame's (no move) and then the
    // picture's, as put_pair; k is the frame's, the one the kick plans read
    uint32_t put_moved(GpuList &list, Vu1Record &k, const PartMove &m) {
        if (walk_ != PartWalk::frame_kept) {
            apply_move(k, m);
            return put(list, RECORDS_ROOM, &k, sizeof(k));
        }
        Vu1Record picture = k;
        apply_move(k, PartMove());
        apply_move(picture, m);
        return put_pair(list, RECORDS_ROOM, &k, &picture, sizeof(k));
    }

    uint32_t put_moved(GpuList &list, Vu1Record280 &k, const PartMove &m) {
        if (walk_ != PartWalk::frame_kept) {
            apply_move(k, m);
            return put(list, RECORDS_ROOM, &k, sizeof(k));
        }
        Vu1Record280 picture = k;
        apply_move(k, PartMove());
        apply_move(picture, m);
        return put_pair(list, RECORDS_ROOM, &k, &picture, sizeof(k));
    }

    // Pictures between will draw this walk's draws (the frame's walk kept for them, or a picture's own walk)
    bool pictures_draw() const {
        return walk_ != PartWalk::frame;
    }

    // A batch of a draw whose record is put twice in the frame's walk kept: the instance its picture between draws
    // (and, for the developers' counters, the draw it is of: draw()'s)
    void name_picture(NativeBatch &nb) const {
        nb.kind = draw_kind_;
        memcpy(nb.id, draw_id_, sizeof(nb.id));
        if (walk_ == PartWalk::frame_kept) {
            nb.picture_instance = nb.instance + 1;
        }
    }

    void draw(uint64_t value, GifFrontEnd &front, NativeSink &canvas) {
        RdDraw d;
        RdCamera cam;
        fetched_.clear();
        if (!rd_fetch(value, d, cam, fetched_)) {
            counts_.lost++;
            return;
        }
        draw_kind_ = d.kind;
        memcpy(draw_id_, d.id, sizeof(draw_id_));
        if (d.program == 0x280) {
            draw_280(d, cam, front, canvas);
            return;
        }
        if (d.program == 0x700) {
            draw_700(d, cam, front, canvas);
            return;
        }
        if (d.program == RD_PROGRAM_GS_STRIP) {
            draw_gs_strip(d, front);
            return;
        }
        if (d.program == RD_PROGRAM_RIPPLE) {
            draw_ripple(d, cam, front, canvas);
            return;
        }
        if (d.program == RD_PROGRAM_PASS) {
            draw_pass(d, front, canvas);
            return;
        }
        if (d.program != 0 && d.program != 0x5A0) {
            counts_.unsupported++;
            unsupported_[d.program]++;
            return;
        }
        counts_.draws++;
        // (program 0x5A0, the shadows: 0x000's maths from the silhouette meshes, no lights and no fog)
        bool shadow = d.program == 0x5A0;
        Vu1Record k = shadow ? vu1_record_5a0(d, cam) : vu1_record_000(d, cam);
        mirror_cut(k.clip, cam);
        // (the XYOFFSET of the context the draw's PRIM picks, before its batches write PRIM: the game's draws keep both
        // contexts' the same)
        const GsRegisterFile &file = front.registers();
        uint64_t offset = file.reg[gs_reg::xyoffset_1 + ((front.prim_in_effect() >> 9) & 1)];
        k.info[1] = int32_t(offset & 0xFFFF);
        k.info[2] = int32_t((offset >> 32) & 0xFFFF);
        const PartMove move = parts_.draw(d, cam, walk_);
        uint32_t record = put_moved(records_, k, move);
        const ViewBounds bounds = shadow ? ViewBounds() : ViewBounds(fetched_bounds(RD_VF_PACKED16), k, move);
        for (const auto &mesh : fetched_) {
            if (mesh->format != (shadow ? RD_VF_SILHOUETTE : RD_VF_PACKED16)) {
                counts_.unsupported++;
                continue;
            }
            const Placed at = place(*mesh);
            for (const RdPart &part : mesh->parts) {
                // what the VU1 run kicks before its strip, as the GS gets it (0x5A0's batches have no A+D packet): once
                // for the part, its batches' all the same
                const RdBatch &b = mesh->batches[part.first_batch];
                if (b.start != RD_PROGRAM_CONTINUE) {
                    front.write(gs_reg::fogcol, d.fogcol); // (an MSCAL: the set-up kicks FOGCOL, VU1 0x3D)
                }
                for (size_t i = 0; i + 1 < b.ad.size(); i += 2) {
                    front.write(uint32_t(b.ad[i]), b.ad[i + 1]);
                }
                front.write(gs_reg::prim, (b.tag[0] >> 47) & 0x7FF);
                counts_.batches += part.batch_count;
                if (part.triangle_count == 0) {
                    continue;
                }
                uint32_t prim = front.prim_in_effect();
                PlacedSurface surface;
                NativeBatch nb;
                nb.program = NativeProgram::vu1_000;
                nb.arena = arena_.buffer;
                nb.first_triangle = at.triangle + part.first_triangle;
                nb.triangles = triangles_.buffer;
                nb.records = records_.buffer;
                nb.triangle_count = part.triangle_count;
                nb.first_vertex = at.vertex + part.first;
                nb.vertex_count = part.count;
                nb.instance = record | ((prim >> 3) & 1) << 30;
                // (program 0x000 leaves the mesh's colours' alpha in RGBAQ as it is: vu1_000_maths.h's lit_colour, the
                // lights' w 1)
                nb.alpha_is_one = part.alpha_is_one;
                nb.bounds = bounds;
                name_picture(nb);
                if ((d.kind == RD_KIND_MAP_RECORD || d.kind == RD_KIND_MAP_OBJECT) && !shadow) {
                    surface.shape = shapes_.of(*mesh, part);
                    std::copy(std::begin(k.vertex), std::end(k.vertex), surface.to_screen.begin());
                    nb.surface = &surface;
                }
                canvas.native_batch(front.registers(), prim, nb);
                counts_.triangles += part.triangle_count;
            }
        }
        fetched_.clear();
    }

    void make(GpuList &l, uint32_t room, uint32_t unit) {
        if (l.buffer && l.map) {
            device_.unmap_host_buffer(*l.buffer, MEMORY_ACCESS_WRITE_BIT);
        }
        BufferCreateInfo info = {};
        // (the card's memory the CPU can write while there is room, else the computer's: a card without Resizable BAR
        // has only 256 MiB of the first, and PreferDevice's fallback, the card's own memory, cannot be mapped)
        info.domain = BufferDomain::LinkedDeviceHost;
        info.size = VkDeviceSize(room) * unit;
        info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        l.buffer = device_.create_buffer(info, nullptr);
        l.map = l.buffer ? static_cast<uint8_t *>(device_.map_host_buffer(*l.buffer, MEMORY_ACCESS_WRITE_BIT)) : nullptr;
        if (!l.map) {
            fprintf(stderr, "[pcr] native draws: no buffer of %llu bytes\n", (unsigned long long)info.size);
            abort();
        }
        l.used = 0;
        l.room = room;
        l.unit = unit;
    }

    // A draw of program 0x700 (the effects): as VU1's run of each batch, its A+D packet (the flipbook's TEX0 perhaps put
    // in), then the strip unless VU1's count of clipped vertices says it is not kicked, its kicked triangles listed
    void draw_700(const RdDraw &d, const RdCamera &cam, GifFrontEnd &front, NativeSink &canvas) {
        counts_.draws++;
        Vu1Record k = vu1_record_700(d, cam);
        mirror_cut(k.clip, cam);
        const GsRegisterFile &file = front.registers();
        uint64_t offset = file.reg[gs_reg::xyoffset_1 + ((front.prim_in_effect() >> 9) & 1)];
        k.info[1] = int32_t(offset & 0xFFFF);
        k.info[2] = int32_t((offset >> 32) & 0xFFFF);
        uint32_t record = put_moved(records_, k, parts_.draw(d, cam, walk_));
        for (const auto &mesh : fetched_) {
            if (mesh->format != RD_VF_PACKED16) {
                counts_.unsupported++;
                continue;
            }
            uint32_t base = place(*mesh).vertex;
            for (const RdBatch &b : mesh->batches) {
                if (b.start != RD_PROGRAM_CONTINUE && b.start != 0x700) {
                    counts_.unsupported++; // (the adapter sends only meshes of 0x700's: rd_mesh_runs_program)
                    continue;
                }
                if (b.start != RD_PROGRAM_CONTINUE) {
                    front.write(gs_reg::fogcol, d.fogcol);
                }
                std::vector<uint64_t> ad = vu1_ad_700(b, d);
                for (size_t i = 0; i + 1 < ad.size(); i += 2) {
                    front.write(uint32_t(ad[i]), ad[i + 1]);
                }
                counts_.batches++;
                Vu1Kicks700 plan;
                if (!vu1_kicks_700(&mesh->vertices[size_t(b.first) * 16], b, k, plan)) {
                    counts_.unsupported++;
                    continue;
                }
                if (!plan.kick) {
                    if (pictures_draw()) {
                        draw_left_out(b, base, record, front, canvas);
                    }
                    continue;
                }
                front.write(gs_reg::prim, (b.tag[0] >> 47) & 0x7FF);
                uint32_t prim = front.prim_in_effect();
                NativeBatch nb;
                nb.program = NativeProgram::vu1_700;
                nb.first_triangle = list_kicked(b, plan.adc, base, pictures_draw(), nb.triangle_count);
                if (nb.triangle_count == 0) {
                    continue;
                }
                nb.arena = arena_.buffer;
                nb.records = records_.buffer;
                nb.triangles = kicked_.buffer;
                nb.instance = record | ((prim >> 3) & 1) << 30;
                name_picture(nb);
                canvas.native_batch(front.registers(), prim, nb);
                counts_.triangles += nb.triangle_count;
            }
        }
        fetched_.clear();
    }

    // A draw of a GIF packet the game built on the CPU (the weapon's trail: render.cpp, parse_gs_strip): written as the
    // GS takes the packet, PRIM from the tag's PRE, Q 1, then each vertex's RGBAQ and XYZ2 (XYZ3 with ADC); its
    // triangles come to the canvas as the front end's primitives. In a picture between, each point t of the way from
    // its partner in the frame before (an untextured strip's), X and Y in 12.4 units rounded, each colour rounded, as
    // the strip's shader
    void draw_gs_strip(const RdDraw &d, GifFrontEnd &front) {
        std::vector<uint32_t> xy, rgba, from;
        for (const auto &mesh : fetched_) {
            if (mesh->format != RD_VF_GS_STRIP) {
                continue;
            }
            for (const RdBatch &b : mesh->batches) {
                for (uint32_t k = 0; k < b.count; k++) {
                    const int32_t *v = &mesh->vertices[size_t(b.first + k) * 8];
                    xy.push_back((uint32_t(v[4]) & 0xFFFF) | (uint32_t(v[5]) & 0xFFFF) << 16);
                    rgba.push_back((uint32_t(v[0]) & 0xFF) | (uint32_t(v[1]) & 0xFF) << 8 | (uint32_t(v[2]) & 0xFF) << 16 |
                                   (uint32_t(v[3]) & 0xFF) << 24);
                }
            }
        }
        const PartMoves::StripPoints *before = parts_.strip(d, xy, rgba, walk_, from);
        size_t at = 0;
        for (const auto &mesh : fetched_) {
            if (mesh->format != RD_VF_GS_STRIP) {
                counts_.unsupported++;
                continue;
            }
            counts_.draws++;
            for (const RdBatch &b : mesh->batches) {
                front.write_packed_tag((b.tag[0] >> 47) & 0x7FF);
                bool untextured = !((front.prim_in_effect() >> 4) & 1);
                bool lerp = before && walk_ == PartWalk::picture && untextured;
                moved_on_cpu_ |= lerp;
                // (the frame's own walk kept: its pictures move the trail by its kicks, numbered here, each with the
                // move the CPU's lerp makes; KF4_PC_TRAIL_KICKS=0, or a kick count off: the frame's pictures walk)
                bool by_kicks = before && untextured && walk_ == PartWalk::frame_kept && trail_kicks_ && !trail_paired_;
                uint32_t first_kick = native_kick_base + uint32_t(trail_moves_.size());
                if (by_kicks) {
                    front.number_native_kicks(first_kick);
                } else if (before && untextured && walk_ == PartWalk::frame_kept) {
                    trail_paired_ = true; // (its picture between would move it on the CPU)
                }
                for (uint32_t k = 0; k < b.count; k++, at++) {
                    const int32_t *v = &mesh->vertices[size_t(b.first + k) * 8];
                    int32_t q[8];
                    memcpy(q, v, sizeof(q));
                    if (by_kicks) {
                        GsnInterpMove m = {};
                        m.w[0] = GSN_IM_FLAT | GSN_IM_XY | GSN_IM_RGBA;
                        m.w[1] = before->rgba[from[at]];
                        m.w[2] = (uint32_t(v[0]) & 0xFF) | (uint32_t(v[1]) & 0xFF) << 8 |
                                 (uint32_t(v[2]) & 0xFF) << 16 | (uint32_t(v[3]) & 0xFF) << 24;
                        m.w[3] = before->xy[from[at]];
                        m.w[4] = (uint32_t(v[4]) & 0xFFFF) | (uint32_t(v[5]) & 0xFFFF) << 16;
                        trail_moves_.push_back(m);
                    }
                    if (lerp) {
                        uint32_t was_xy = before->xy[from[at]], was_rgba = before->rgba[from[at]];
                        q[4] = int32_t(lerped(uint32_t(v[4]) & 0xFFFF, was_xy & 0xFFFF));
                        q[5] = int32_t(lerped(uint32_t(v[5]) & 0xFFFF, was_xy >> 16));
                        for (int c = 0; c < 4; c++) {
                            q[c] = int32_t(lerped(uint32_t(v[c]) & 0xFF, (was_rgba >> (8 * c)) & 0xFF));
                        }
                    }
                    front.write_packed_qword(0x1, uint32_t(q[0]) | uint64_t(uint32_t(q[1])) << 32,
                                             uint32_t(q[2]) | uint64_t(uint32_t(q[3])) << 32); // RGBAQ
                    front.write_packed_qword(0x5, uint32_t(q[4]) | uint64_t(uint32_t(q[5])) << 32,
                                             uint32_t(q[6]) | uint64_t(uint32_t(q[7])) << 32); // XYZ2 (XYZ3: ADC)
                }
                if (by_kicks) {
                    if (front.native_kick_next() != native_kick_base + uint32_t(trail_moves_.size())) {
                        trail_paired_ = true; // (a kick count off: never)
                    }
                    front.stop_native_kicks();
                }
                counts_.batches++;
            }
        }
        fetched_.clear();
    }

    // A draw of the reflection's rippled water (RD_PROGRAM_RIPPLE: ripple.hpp): each block of the part a strip, PRIM
    // written as the strip's tag's PRE writes it (a strip, textured, blended); its triangles those the EE does not give
    // ADC, drawn by shaders/pcr_ndripple.vert with RGBAQ's colour and FOG's fog as the chain left them (the TEX0, ALPHA
    // and CLAMP of the strips are the chain's own writes, before and after the draws)
    void draw_ripple(const RdDraw &d, const RdCamera &cam, GifFrontEnd &front, NativeSink &canvas) {
        counts_.draws++;
        RippleRecord k = ripple_record(d, cam);
        const GsRegisterFile &file = front.registers();
        k.info[3] = int32_t(uint32_t(file.reg[gs_reg::rgbaq]));
        k.fog[0] = float((file.reg[gs_reg::fog] >> 56) & 0xFF);
        // (the world's and the reflection's move with the picture's camera)
        const PartMove move = parts_.draw(d, cam, walk_);
        uint32_t record = 0;
        bool put_record = false;
        for (const auto &mesh : fetched_) {
            uint32_t n = uint32_t(mesh->vertices.size() / 16), total = 0;
            for (const RdBatch &b : mesh->batches) {
                total += b.count;
            }
            // (the block's vertices in order, its batches' together: Wobble_DrawRippledModel reads them so)
            if (mesh->format != RD_VF_PACKED16 || total != n || n == 0) {
                counts_.unsupported++;
                continue;
            }
            front.write(gs_reg::prim, 0x54);
            uint32_t prim = front.prim_in_effect();
            if (!put_record) {
                uint64_t offset = file.reg[gs_reg::xyoffset_1 + ((prim >> 9) & 1)];
                k.info[0] = int32_t(offset & 0xFFFF);
                k.info[1] = int32_t((offset >> 32) & 0xFFFF);
                record = put_ripple(k, move);
                put_record = true;
            }
            uint32_t base = place(*mesh).vertex;
            ripple_adc(mesh->vertices.data(), n, k, adc_);
            counts_.batches++;
            NativeBatch nb;
            nb.program = NativeProgram::ripple;
            nb.first_triangle = list_ripple(adc_, base, nb.triangle_count);
            if (nb.triangle_count == 0) {
                continue;
            }
            nb.arena = arena_.buffer;
            nb.records = records_ripple_.buffer;
            nb.triangles = kicked_.buffer;
            nb.instance = record;
            name_picture(nb);
            canvas.native_batch(front.registers(), prim, nb);
            counts_.triangles += nb.triangle_count;
        }
        fetched_.clear();
    }

    // A draw of a screen pass (RD_PROGRAM_PASS: pass_draw.hpp): its packets as the PS2 path's, written as the GS takes
    // them; their primitives come to the canvas as the front end's. In a picture between, t of the way from the same pass
    // of the frame before (moved on the CPU: the walk is not kept to be drawn again), and the frame drawn read where the
    // picture is drawn, as frame_interp.c writes the PS2 path's TEX0 (ad_write); the frame shown before's pass reads the
    // frame shown kept (0xF2), between the marks that have the canvas read it (0xF4, 0xF5), as frame_interp.c puts them
    // around the PS2 path's packet
    void draw_pass(const RdDraw &d, GifFrontEnd &front, NativeSink &canvas) {
        counts_.draws++;
        RdPass p;
        rd_pass_of(d, p);
        const GsRegisterFile &file = front.registers();
        // (frame_interp.c keeps the frame shown when a pass reads it: so for the frame's own walk kept, the pictures')
        bool kept = walk_ == PartWalk::frame_kept || (shown_kept_ && shown_kept_fbp_ * 32 == p.frame_tbp);
        PassMove move = passes_.pass(p, file.reg[gs_reg::tex0_1], kept, walk_, picture_t_);
        if (move.mode != 0 && walk_ == PartWalk::frame_kept) {
            // (the frame's own walk kept: its pictures move the pass by its kicks, numbered here, each with the move
            // pass_stream makes on the CPU at the picture's time (under water, the wobble's texels: every frame);
            // KF4_PC_PASS_KICKS=0, the frame shown before blended in, or a kick count off: the frame's pictures walk)
            if (pass_kicks_ && !trail_paired_ && walk_pass_by_kicks(p, move, front)) {
                counts_.batches++;
                return;
            }
            trail_paired_ = true; // (its picture between would move it on the CPU)
        }
        if (walk_ != PartWalk::picture) {
            move = PassMove();
        }
        moved_on_cpu_ |= move.mode != 0;
        uint32_t from = 0xFFFFFFFFu, to = 0;
        if (walk_ == PartWalk::picture && p.pass != RD_PASS_PREVIOUS) {
            from = p.frame_tbp;
            to = uint32_t(file.reg[gs_reg::frame_1] & 0x1FF) * 32;
        }
        bool reads_kept = walk_ == PartWalk::picture && p.pass == RD_PASS_PREVIOUS && kept;
        if (reads_kept) {
            canvas.frame_mark(uint64_t(0xF4) << 32);
        }
        stream_.q.clear();
        pass_stream(p, move, stream_);
        if (stream_.q.empty()) {
            counts_.unsupported++;
            unsupported_[RD_PROGRAM_PASS]++;
        }
        walk_packets(stream_, front, from, to);
        if (reads_kept) {
            canvas.frame_mark(uint64_t(0xF5) << 32);
        }
        counts_.batches++;
    }

    // (draw_pass, the frame's own walk kept) A pass that its pictures move, drawn at the frame's time with its kicks
    // numbered (as draw_gs_strip numbers a trail's), each with the move pass_stream would make on the CPU (a FLAT move:
    // gif_moves.h's kick_now, the same numbers). False: a move the GPU does not make (nothing drawn: the caller walks it)
    bool walk_pass_by_kicks(const RdPass &p, const PassMove &move, GifFrontEnd &front) {
        stream_.q.clear();
        pass_kick_moves_.clear();
        if (!pass_stream_moves(p, move, stream_, pass_kick_moves_) || stream_.q.empty()) {
            return false;
        }
        const uint32_t first = native_kick_base + uint32_t(trail_moves_.size());
        front.number_native_kicks(first);
        walk_packets(stream_, front, 0xFFFFFFFFu, 0);
        const uint32_t next = front.native_kick_next();
        front.stop_native_kicks();
        if (next != first + uint32_t(pass_kick_moves_.size())) {
            trail_paired_ = true; // (a kick count off: never; drawn, the frame's pictures walk)
            return true;
        }
        for (const PassKickMove &k : pass_kick_moves_) {
            GsnInterpMove m = {};
            if (k.flags != 0) {
                m.w[0] = GSN_IM_FLAT | ((k.flags & PASS_KICK_XY) ? GSN_IM_XY : 0u) |
                         ((k.flags & PASS_KICK_RGBA) ? GSN_IM_RGBA : 0u) | ((k.flags & PASS_KICK_UV) ? GSN_IM_UV : 0u);
                m.w[1] = k.rgba_was;
                m.w[2] = k.rgba_now;
                m.w[3] = k.xy_was;
                m.w[4] = k.xy_now;
                // (U and V in texels, and what is added at t 0: pass_draw.cpp's lerp_texel, b + (a - b) u)
                const float bu = float(k.uv_now & 0x3FFF) / 16.0f, bv = float((k.uv_now >> 16) & 0x3FFF) / 16.0f;
                const float au = float(k.uv_was & 0x3FFF) / 16.0f, av = float((k.uv_was >> 16) & 0x3FFF) / 16.0f;
                const float f[4] = {bu, bv, au - bu, av - bv};
                memcpy(&m.w[5], f, sizeof(f));
            }
            trail_moves_.push_back(m);
        }
        return true;
    }

    // GIF packets built on the CPU (PACKED tags and their qwords), written as the GS takes them; a TEX0 write whose TBP0
    // is from made to, to
    void walk_packets(const PassStream &s, GifFrontEnd &front, uint32_t from, uint32_t to) {
        size_t n = s.q.size() / 2;
        for (size_t i = 0; i < n;) {
            uint64_t tag = s.q[i * 2], regs = s.q[i * 2 + 1];
            i++;
            uint32_t nloop = uint32_t(tag & 0x7FFF), nreg = uint32_t(tag >> 60);
            nreg = nreg ? nreg : 16;
            if ((tag >> 46) & 1) {
                front.write_packed_tag((tag >> 47) & 0x7FF);
            } else {
                front.write_packed_tag_no_pre();
            }
            for (uint32_t k = 0; k < nloop * nreg && i < n; k++, i++) {
                uint32_t desc = uint32_t(regs >> ((k % nreg) * 4)) & 0xF;
                uint64_t lo = s.q[i * 2], hi = s.q[i * 2 + 1];
                if (desc == 0xE && ((hi & 0xFF) == gs_reg::tex0_1 || (hi & 0xFF) == gs_reg::tex0_2) &&
                    (lo & 0x3FFF) == from) {
                    lo = (lo & ~uint64_t(0x3FFF)) | to;
                }
                front.write_packed_qword(desc, lo, hi);
            }
        }
    }

    // A water draw's record with its move (in the frame's walk kept, the frame's and then its picture's, as put_pair)
    uint32_t put_ripple(RippleRecord &k, const PartMove &m) {
        // (RIPPLE_LIFT_WHOLE: the pictures' S and T from the lifted place moved whole, ripple_maths.h's moved_lift;
        // KF4_PC_RIPPLE_LIFT=0: by moved(), as before)
        int32_t moving = (m.flags & VU1_MOVE_CAMERA) ? RIPPLE_MOVE_CAMERA | (ripple_lift_ ? RIPPLE_LIFT_WHOLE : 0) : 0;
        if (walk_ != PartWalk::frame_kept) {
            k.info[2] |= moving;
            return put(records_ripple_, RECORDS_ROOM, &k, sizeof(k));
        }
        RippleRecord picture = k;
        picture.info[2] |= moving;
        return put_pair(records_ripple_, RECORDS_ROOM, &k, &picture, sizeof(k));
    }

    // A water strip's triangles (kicks 2 to n - 1 without ADC), listed: each the arena's numbers of its three corners
    // (and the kick's again). Their first's place; n their count.
    uint32_t list_ripple(const std::vector<uint8_t> &adc, uint32_t base, uint32_t &n) {
        n = 0;
        for (size_t kick = 2; kick < adc.size(); kick++) {
            n += !adc[kick];
        }
        if (n == 0) {
            return 0;
        }
        if (!kicked_.buffer || kicked_.used + n > kicked_.room) {
            make(kicked_, std::max(kicked_.room ? kicked_.room : TRIANGLES_FIRST, n), 16);
        }
        uint32_t first = kicked_.used;
        uint32_t *out = reinterpret_cast<uint32_t *>(kicked_.map) + size_t(first) * 4;
        for (uint32_t kick = 2; kick < uint32_t(adc.size()); kick++) {
            if (adc[kick]) {
                continue;
            }
            out[0] = base + kick - 2;
            out[1] = base + kick - 1;
            out[2] = base + kick;
            out[3] = base + kick;
            out += 4;
        }
        kicked_.used += n;
        return first;
    }

    // now, moved t of the way back to was (the strip shader's rounding: u = 1 - t)
    uint32_t lerped(uint32_t now, uint32_t was) const {
        return uint32_t(int32_t(now) + int32_t(std::floor(float(int32_t(was) - int32_t(now)) * picture_u_ + 0.5f)));
    }

    // A draw's record into a list of records (a new list when full): its number there
    uint32_t put(GpuList &list, uint32_t room, const void *record, uint32_t bytes) {
        if (!list.buffer || list.used == list.room) {
            make(list, room, bytes);
        }
        memcpy(list.map + size_t(list.used) * bytes, record, bytes);
        return list.used++;
    }

    // A draw's two records side by side in one list (the frame's, then its picture's): the first's number, the
    // second's the next (an instance plus one: the record is its low bits)
    uint32_t put_pair(GpuList &list, uint32_t room, const void *first, const void *second, uint32_t bytes) {
        if (!list.buffer || list.used + 2 > list.room) {
            make(list, room, bytes);
        }
        uint32_t at = list.used;
        memcpy(list.map + size_t(at) * bytes, first, bytes);
        memcpy(list.map + size_t(at + 1) * bytes, second, bytes);
        list.used += 2;
        return at;
    }

    // Where a mesh is in the arena: its first vertex's number, and its parts' first triangle's in the triangles' buffer
    struct Placed {
        uint32_t vertex, triangle;
        MeshBounds bounds;
    };

    // The boxes round the vertices of the meshes of a draw (fetched_)
    MeshBounds fetched_bounds(uint32_t format) {
        MeshBounds all;
        for (const auto &mesh : fetched_) {
            if (mesh->format == format) {
                all.take(place(*mesh).bounds);
            }
        }
        return all;
    }

    // A draw of program 0x280 (the skinned models): its parts, each with its sphere-mapped shine over it where it has
    // one. What of them is in view is the GPU's to tell (pcr_nd280.vert).
    void draw_280(const RdDraw &d, const RdCamera &cam, GifFrontEnd &front, NativeSink &canvas) {
        counts_.draws++;
        Vu1Record280 k = vu1_record_280(d, cam);
        mirror_cut(k.clip, cam);
        const GsRegisterFile &file = front.registers();
        for (int c = 0; c < 2; c++) {
            uint64_t offset = file.reg[gs_reg::xyoffset_1 + c];
            k.offset[2 * c] = int32_t(offset & 0xFFFF);
            k.offset[2 * c + 1] = int32_t((offset >> 32) & 0xFFFF);
        }
        NativeBatch nb;
        nb.program = NativeProgram::vu1_280;
        const PartMove move = parts_.draw(d, cam, walk_);
        nb.instance = put_moved(records_280_, k, move);
        nb.bounds = ViewBounds(fetched_bounds(RD_VF_FLOAT_SKIN), k, move);
        nb.records = records_280_.buffer;
        // (the first pass: every corner's alpha the colour's scale and bias's, min(w * 0 + 128, 255), when they are 0
        // and 128; the sphere pass's alpha is vertex 1's of the same, the same 0x80)
        nb.alpha_is_one = k.scale[3] == 0.0f && k.bias[3] == 128.0f;
        const bool one_alpha = k.scale[3] == 0.0f && k.bias[3] >= 1.0f && k.bias[3] <= 128.0f;
        nb.corner_alpha = one_alpha ? uint8_t(k.bias[3]) : 0;
        for (const auto &mesh : fetched_) {
            if (mesh->format != RD_VF_FLOAT_SKIN) {
                counts_.unsupported++;
                continue;
            }
            const Placed at = place(*mesh);
            nb.arena = arena_.buffer;
            nb.triangles = triangles_.buffer;
            for (const RdPart &part : mesh->parts) {
                draw_part_280(*mesh, part, at, d.fogcol, nb, front, canvas);
            }
        }
        fetched_.clear();
    }

    // A part of a skinned mesh placed at `at`: whole where its shines may follow all its skins, else its batches one
    // after another. of_draw: what its draw's batches have in common (the record alone for the instance)
    void draw_part_280(const RdMeshData &mesh, const RdPart &part, const Placed &at, uint64_t fogcol,
                       const NativeBatch &of_draw, GifFrontEnd &front, NativeSink &canvas) {
        const RdBatch &b = mesh.batches[part.first_batch];
        if (b.start != RD_PROGRAM_CONTINUE) {
            front.write(gs_reg::fogcol, fogcol); // (an MSCAL: the set-up kicks FOGCOL)
        }
        counts_.batches += part.batch_count;
        if (part.batch_count == 1 || !b.sphere || shine_may_wait(b, of_draw.alpha_is_one, front)) {
            draw_run_280(b, part.first, part.count, part.first_triangle, part.triangle_count, at, of_draw, front, canvas);
            return;
        }
        uint32_t first_triangle = part.first_triangle;
        const uint32_t triangle_end = part.first_triangle + part.triangle_count;
        for (uint32_t i = 0; i < part.batch_count; i++) {
            const RdBatch &one = mesh.batches[part.first_batch + i];
            const uint32_t triangles = uint32_t(one.triangles.size() / 3);
            draw_run_280(one, one.first, one.count, first_triangle, triangles, at, of_draw, front, canvas);
            first_triangle += triangles;
            if (triangles == 0 || first_triangle == triangle_end) {
                continue;
            }
            // (the part's other batches write the registers these two passes left: nothing of them is skipped)
            NativeBatch rest = of_draw;
            rest.first_triangle = at.triangle + first_triangle;
            rest.triangle_count = triangle_end - first_triangle;
            rest.first_vertex = at.vertex + 2 * (one.first + one.count);
            rest.vertex_count = part.first + part.count - (one.first + one.count);
            if (canvas.lengthen_pair(rest)) {
                counts_.triangles += 2 * rest.triangle_count;
                return;
            }
        }
    }

    // Vertices and triangles of a skinned mesh drawn with b's registers: the skin, then its shine
    void draw_run_280(const RdBatch &b, uint32_t first, uint32_t count, uint32_t first_triangle, uint32_t triangle_count,
                      const Placed &at, const NativeBatch &of_draw, GifFrontEnd &front, NativeSink &canvas) {
        for (uint32_t pass = 0; pass < 1u + b.sphere; pass++) {
            write_all(pass ? b.ad2 : b.ad, front);
            front.write(gs_reg::prim, ((pass ? b.tag2[0] : b.tag[0]) >> 47) & 0x7FF);
            if (triangle_count == 0) {
                continue;
            }
            const uint32_t prim = front.prim_in_effect();
            NativeBatch nb = of_draw;
            nb.first_triangle = at.triangle + first_triangle;
            nb.triangle_count = triangle_count;
            nb.first_vertex = at.vertex + 2 * first;
            nb.vertex_count = count;
            nb.sphere_follows = pass == 0 && b.sphere;
            nb.instance |= ((prim >> 9) & 1) << 28 | pass << 29 | ((prim >> 3) & 1) << 30;
            name_picture(nb);
            canvas.native_batch(front.registers(), prim, nb);
            counts_.triangles += triangle_count;
        }
    }

    // Whether a part's skins may all be drawn before its shines (scn_group.h: a shine shows only where its own skin is
    // still frontmost). So it is where each skin hides what is behind it: opaque, no texel cut out, and both passes test
    // Z GEQUAL in one Z buffer, which the skin writes.
    static bool shine_may_wait(const RdBatch &b, bool alpha_is_one, const GifFrontEnd &front) {
        const GsRegisterFile &file = front.registers();
        const uint32_t skin = uint32_t(b.tag[0] >> 47) & 0x7FF, shine = uint32_t(b.tag2[0] >> 47) & 0x7FF;
        if (!(file.reg[gs_reg::prmodecont] & 1)) {
            return false; // (PRMODE's fields, not PRIM's: no model's)
        }
        // (a register of a pass's context: as its packet writes it, else as it is)
        const auto of = [&](uint32_t reg_1, uint32_t prim, std::initializer_list<const std::vector<uint64_t> *> packets) {
            const uint32_t reg = reg_1 + ((prim >> 9) & 1);
            uint64_t value = file.reg[reg];
            for (const std::vector<uint64_t> *ad : packets) {
                for (size_t i = 0; i + 1 < ad->size(); i += 2) {
                    value = (*ad)[i] == reg ? (*ad)[i + 1] : value;
                }
            }
            return value;
        };
        const auto of_skin = [&](uint32_t reg_1) { return of(reg_1, skin, {&b.ad}); };
        const auto of_shine = [&](uint32_t reg_1) { return of(reg_1, shine, {&b.ad, &b.ad2}); };
        const uint64_t test = of_skin(gs_reg::test_1), test2 = of_shine(gs_reg::test_1), zbuf = of_skin(gs_reg::zbuf_1);
        const bool by_alpha = (of_skin(gs_reg::alpha_1) & 0xFF) == 0x44; // (Cs As + Cd (1 - As): Cs where As is 1)
        const bool opaque = !((skin >> 6) & 1) || (by_alpha && alpha_is_one);
        // (the texture's alpha is the pixel's where it is textured and TEX0's TCC is set)
        const bool own_alpha = !((skin >> 4) & 1) || !((of_skin(gs_reg::tex0_1) >> 34) & 1);
        const bool always = !(test & 1) || ((test >> 1) & 7) == 1;
        const bool cut_out = !always && !(own_alpha && alpha_is_one && alpha_test_passes_one(test));
        const auto by_z = [](uint64_t t) { return ((t >> 14) & 1) == 0 && ((t >> 16) & 7) == 5; }; // (no DATE; GEQUAL)
        const bool writes_z = ((zbuf >> 32) & 1) == 0;
        const bool one_z = (zbuf & 0x0F0001FFu) == (of_shine(gs_reg::zbuf_1) & 0x0F0001FFu);
        return opaque && !cut_out && by_z(test) && by_z(test2) && writes_z && one_z;
    }

    static void write_all(const std::vector<uint64_t> &ad, GifFrontEnd &front) {
        for (size_t i = 0; i + 1 < ad.size(); i += 2) {
            front.write(uint32_t(ad[i]), ad[i + 1]);
        }
    }

    // A batch VU1 kicks nothing of (every vertex clipped: an effect wholly out of the frame's view), its triangles listed
    // for the pictures between only (list_kicked's left out), and PRIM from its tag given to the canvas
    // without writing it: VU1 kicks neither, so the GS's registers stay as the frame leaves them.
    void draw_left_out(const RdBatch &b, uint32_t base, uint32_t record, GifFrontEnd &front, NativeSink &canvas) {
        NativeBatch nb;
        nb.program = NativeProgram::vu1_700;
        nb.first_triangle = list_kicked(b, nullptr, base, true, nb.triangle_count);
        if (nb.triangle_count == 0) {
            return;
        }
        GsRegisterFile file = front.registers();
        file.reg[gs_reg::prim] = (b.tag[0] >> 47) & 0x7FF;
        uint32_t prim = uint32_t(file.reg[gs_reg::prim]);
        if (!(file.reg[gs_reg::prmodecont] & 1)) {
            prim = (prim & 7) | (uint32_t(file.reg[gs_reg::prmode]) & 0x7F8); // (GifFrontEnd::prim_in_effect's)
        }
        nb.arena = arena_.buffer;
        nb.records = records_.buffer;
        nb.triangles = kicked_.buffer;
        nb.first_vertex = base + b.first;
        nb.vertex_count = b.count;
        nb.instance = record | ((prim >> 3) & 1) << 30;
        name_picture(nb);
        canvas.native_batch(file, prim, nb);
        counts_.triangles += nb.triangle_count;
    }

    // The triangles VU1 kicks of a batch of program 0x700's (those whose kick has no ADC), listed: each the arena's
    // numbers of its corners and of its kick. Their first's place; n their count.
    // With pictures between to draw (left_out_too), the triangles VU1 left out too, their kick's slot with bit 31 set:
    // the frame does not draw them, a picture between draws them whole (port/render/shaders/whole_triangle.h): in a
    // fast turn of the mouse the pictures turn far past the frame, to the characters and effects VU1 left out of it.
    // adc null: VU1 kicks none of the batch (every triangle left out).
    uint32_t list_kicked(const RdBatch &b, const bool *adc, uint32_t base, bool left_out_too, uint32_t &n) {
        n = 0;
        for (size_t i = 0; i + 2 < b.triangles.size(); i += 3) {
            bool out = adc == nullptr || adc[b.triangles[i + 2]];
            n += !out || left_out_too;
        }
        if (n == 0) {
            return 0;
        }
        if (!kicked_.buffer || kicked_.used + n > kicked_.room) {
            make(kicked_, std::max(kicked_.room ? kicked_.room : TRIANGLES_FIRST, n), 16);
        }
        uint32_t first = kicked_.used;
        uint32_t *out = reinterpret_cast<uint32_t *>(kicked_.map) + size_t(first) * 4;
        const uint32_t first_vertex = base + b.first;
        for (size_t i = 0; i + 2 < b.triangles.size(); i += 3) {
            uint32_t kick = b.triangles[i + 2];
            bool left_out = adc == nullptr || adc[kick];
            if (left_out && !left_out_too) {
                continue;
            }
            out[0] = first_vertex + b.triangles[i];
            out[1] = first_vertex + b.triangles[i + 1];
            out[2] = first_vertex + kick;
            out[3] = (first_vertex + kick) | (left_out ? 0x80000000u : 0u);
            out += 4;
        }
        kicked_.used += n;
        return first;
    }

    // The mesh's place (put there the first time it is drawn into this arena, its parts' triangles with it)
    static MeshBounds bounds_of(const RdMeshData &m) {
        switch (m.format) {
        case RD_VF_PACKED16:
            return packed_mesh_bounds(m.vertices);
        case RD_VF_FLOAT_SKIN:
            return skinned_mesh_bounds(m.vertices);
        default:
            return {};
        }
    }

    Placed place(const RdMeshData &m) {
        auto it = placed_.find(m.id);
        if (it != placed_.end()) {
            return it->second;
        }
        const uint32_t n = uint32_t(m.vertices.size() * sizeof(int32_t) / VERTEX_BYTES);
        if (!arena_.buffer || arena_.used + n > arena_.room) {
            // (full: a new arena, twice the size, the meshes put in it again as they are drawn. As many triangles as
            // vertices: a kick makes one at most, so the triangles' buffer is never the full one)
            const uint32_t room = std::max(std::min(arena_.room ? arena_.room * 2 : ARENA_FIRST, ARENA_MOST), n);
            make(arena_, room, VERTEX_BYTES);
            make(triangles_, room, 16);
            placed_.clear();
            counts_.arenas++;
        }
        const Placed at = {arena_.used, triangles_.used, bounds_of(m)};
        memcpy(arena_.map + size_t(at.vertex) * VERTEX_BYTES, m.vertices.data(), size_t(n) * VERTEX_BYTES);
        arena_.used += n;
        if (!m.parts.empty()) {
            place_triangles(m, at);
            triangles_.used += m.parts.back().first_triangle + m.parts.back().triangle_count;
        }
        placed_[m.id] = at;
        counts_.meshes_placed++;
        return at;
    }

    // The triangles of a mesh's batches in the triangles' buffer: a uvec4 each, the arena's numbers of its corners, and
    // of its kick with how many of the two kicks before it are the batch's (bits 28-29: VU1's clipping looks at those)
    void place_triangles(const RdMeshData &m, const Placed &at) {
        uint32_t *out = reinterpret_cast<uint32_t *>(triangles_.map) + size_t(at.triangle) * 4;
        const uint32_t numbers = rd_vertex_words(m.format) * 4 / VERTEX_BYTES; // (a vertex takes)
        for (const RdBatch &b : m.batches) {
            const uint32_t first = at.vertex + numbers * b.first;
            for (size_t i = 0; i + 2 < b.triangles.size(); i += 3) {
                const uint32_t kick = b.triangles[i + 2];
                out[0] = first + numbers * b.triangles[i];
                out[1] = first + numbers * b.triangles[i + 1];
                out[2] = first + numbers * kick;
                out[3] = (first + numbers * kick) | std::min(kick, 2u) << 28;
                out += 4;
            }
        }
    }

    Device &device_;
    GpuList arena_, triangles_, records_, records_280_, records_ripple_, kicked_;
    std::vector<uint8_t> adc_; // (a water strip's ADC)
    SurfaceShapes shapes_;
    PassMoves passes_;
    PassStream stream_;
    bool shown_kept_ = false;    // (since the frame's first picture between: the frame shown kept, 0xF2)
    uint32_t shown_kept_fbp_ = 0;
    float picture_t_ = 1.0f;
    std::unordered_map<RdMesh, Placed> placed_; // the meshes in the arena
    std::vector<std::shared_ptr<const RdMeshData>> fetched_;
    // (the draw being drawn's kind and identity: name_picture gives them to its batches, for the developers' counters)
    uint32_t draw_kind_ = 0, draw_id_[3] = {};
    PartMoves parts_;
    PartWalk walk_ = PartWalk::frame;
    bool frame_kept_ = false, trail_paired_ = false, moved_on_cpu_ = false;
    // (the frame's own walk kept) the trails' kicks' moves (take_trail_moves), and KF4_PC_TRAIL_KICKS (0: a trail
    // paired refuses the frame's own walk, its pictures walked, as before)
    std::vector<GsnInterpMove> trail_moves_;
    bool trail_kicks_ = trail_kicks_wanted();
    const bool ripple_lift_ = !(getenv("KF4_PC_RIPPLE_LIFT") && strcmp(getenv("KF4_PC_RIPPLE_LIFT"), "0") == 0);
    static bool trail_kicks_wanted() {
        const char *v = getenv("KF4_PC_TRAIL_KICKS");
        return !(v && strcmp(v, "0") == 0);
    }
    // (likewise the screen passes' kicks: walk_pass_by_kicks; KF4_PC_PASS_KICKS=0: a pass that moves refuses the frame's
    // own walk, as before)
    std::vector<PassKickMove> pass_kick_moves_;
    bool pass_kicks_ = pass_kicks_wanted();
    static bool pass_kicks_wanted() {
        const char *v = getenv("KF4_PC_PASS_KICKS");
        return !(v && strcmp(v, "0") == 0);
    }
    float picture_u_ = 0.0f; // (1 - the picture's t)

public:
    std::map<uint32_t, uint64_t> unsupported_; // (the draws not drawn, by program)
};

NativeDraws::NativeDraws(Device &device) : impl_(std::make_unique<Impl>(device)) {}
NativeDraws::~NativeDraws() = default;

int NativeDraws::kinds() {
    // (programs 0x000, 0x280, 0x5A0 and 0x700; the reflection's water, RD_PROGRAM_RIPPLE; the screen passes,
    // RD_PROGRAM_PASS)
    return PORT_ND_MAP | PORT_ND_SKY | PORT_ND_ITEMS | PORT_ND_PICKED | PORT_ND_OBJECTS | PORT_ND_SKINNED | PORT_ND_ARM |
           PORT_ND_GOLD | PORT_ND_SHADOWS | PORT_ND_EFFECTS | PORT_ND_WATER | PORT_ND_PASSES;
}

void NativeDraws::met(uint64_t value, GifFrontEnd &front, NativeSink &canvas) {
    impl_->met(value, front, canvas);
}

void NativeDraws::frame_mark(uint64_t value) {
    impl_->frame_mark(value);
}

void NativeDraws::set_picture(const GsnInterpPicture *picture) {
    impl_->set_picture(picture);
}
bool NativeDraws::moved_on_cpu() const {
    return impl_->moved_on_cpu();
}

void NativeDraws::begin_frame_kept() {
    impl_->begin_frame_kept();
}

void NativeDraws::end_frame_kept() {
    impl_->end_frame_kept();
}

bool NativeDraws::trail_paired() const {
    return impl_->trail_paired();
}

std::vector<GsnInterpMove> NativeDraws::take_trail_moves() {
    return impl_->take_trail_moves();
}

NativeCounts NativeDraws::counts() const {
    return impl_->counts();
}

void NativeDraws::print_counts(FILE *out) const {
    const NativeCounts c = impl_->counts();
    fprintf(out,
            "[stats] pc native draws: %llu draws, %llu batches (%llu triangles); %llu lost (their slot reused), %llu of a "
            "program not drawn yet; %llu meshes placed in %llu arenas\n",
            (unsigned long long)c.draws, (unsigned long long)c.batches, (unsigned long long)c.triangles,
            (unsigned long long)c.lost, (unsigned long long)c.unsupported, (unsigned long long)c.meshes_placed,
            (unsigned long long)c.arenas);
    fprintf(out, "[stats] pc native draws in pictures between: %llu moved by their own matrices, %llu trails paired\n",
            (unsigned long long)c.moved_models, (unsigned long long)c.paired_strips);
    for (const auto &[program, n] : impl_->unsupported_) {
        fprintf(out, "[stats] pc native draws not drawn yet: program 0x%x, %llu draws\n", program, (unsigned long long)n);
    }
}

} // namespace pcr
