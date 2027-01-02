/* PC-only: see coop_banks.h. */
#include "coop_banks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_bank_memory.h"
#include "coop_file.h"
#include "player/player.h"
#include "port/platform.h"

#define FIRST_VOICE 11           /* of the driver's 16, for COOP_BANKS of them */
#define NUMBERS 128              /* of a kind */
#define SAMPLE_BYTES_MOST 0x1A400u /* the game's own room for a weapon's (sw_bank); the longest is 102,720 */
#define HEADER_BYTES_MOST 0x1000u
#define HEARD 2500.0f            /* as Sound_PlayTrackedAt's */
#define NOTE 0x3C

extern PlayerState player_state;
extern u8 game_options[0x10]; /* [2]: the sound volume */

int Sound_NextVoice(int slot);
int Sound_StepUpload(void);
int SoundDriver_LoadVoiceAt(int voice_index, int header_data, int header_size, int sample_data, int sample_size, int unk1B, int dest);
int SoundDriver_IsTransferDone(int channel);
int SoundDriver_SetVoiceVolume(u32 voice_index, s16 value);
int SoundDriver_NoteOn(u32 slot, int voice_index, char channel, char program, char note, char volume, s16 bend, char pan);

static const struct {
    const char *name;
    int first; /* the file of number 0 */
} files[] = {[COOP_BANK_WEAPON] = {"snd/sw%03d", 0x96}, [COOP_BANK_SPELL] = {"snd/mg%03d", 0}};

static CoopBank banks[COOP_BANKS];
static u8 silent[2][NUMBERS]; /* no such file, or not one to be loaded: not looked for again */
/* (static memory: the driver is given its EE address) */
static u8 samples[SAMPLE_BYTES_MOST] __attribute__((aligned(64)));
static u8 header[HEADER_BYTES_MOST] __attribute__((aligned(64)));

static int find(CoopBankKind kind, int number) {
    int i;

    for (i = 0; i < COOP_BANKS; i++) {
        if (banks[i].size != 0 && banks[i].kind == (int)kind && banks[i].number == number) {
            return i;
        }
    }
    return -1;
}

/* The size rounded up to the 64 bytes the sound memory takes at a time (less, and the driver finds more sent than it asked); 0: not
   there */
static u32 read_into(u8 *out, size_t most, const char *format, int number) {
    char name[32];
    uint8_t *data;
    size_t size;

    snprintf(name, sizeof(name), format, number);
    data = CoopFile_Read(name, most, &size);
    if (data == NULL) {
        return 0;
    }
    memset(out, 0, most);
    memcpy(out, data, size);
    free(data);
    return ((u32)size + 63u) & ~63u;
}

/* As Sound_LoadSwBank does it. What is under way for the game's own banks is let finish first */
static int send(int bank, u32 header_size) {
    const int voice = FIRST_VOICE + bank;
    int sent;

    while (Sound_StepUpload() == 0) {
    }
    sent = SoundDriver_LoadVoiceAt(voice, EE_WORD(header), (int)header_size, EE_WORD(samples), (int)banks[bank].size, 0, (int)banks[bank].at);
    while (SoundDriver_IsTransferDone(0) == 0) {
    }
    return sent == voice;
}

static int load(CoopBankKind kind, int number) {
    char format[32];
    u32 sample_size, header_size;
    int bank;

    snprintf(format, sizeof(format), "%s.bd", files[kind].name);
    sample_size = read_into(samples, sizeof(samples), format, files[kind].first + number);
    snprintf(format, sizeof(format), "%s.hd", files[kind].name);
    header_size = sample_size != 0 ? read_into(header, sizeof(header), format, files[kind].first + number) : 0;
    if (header_size == 0) {
        silent[kind][number] = 1;
        return -1;
    }
    bank = CoopBankMemory_Place(banks, sample_size, (u32)port_vblank_count());
    if (bank < 0) {
        return -1;
    }
    banks[bank].kind = (int)kind;
    banks[bank].number = number;
    if (!send(bank, header_size)) {
        port_event("co-op: the sounds of %s %d could not be loaded", kind == COOP_BANK_WEAPON ? "weapon" : "spell", number);
        banks[bank].size = 0;
        silent[kind][number] = 1;
        return -1;
    }
    return bank;
}

int CoopBanks_Want(CoopBankKind kind, int number) {
    int bank;

    if (number < 0 || number >= NUMBERS || silent[kind][number]) {
        return 0;
    }
    bank = find(kind, number);
    if (bank < 0) {
        bank = load(kind, number);
    }
    if (bank < 0) {
        return 0;
    }
    banks[bank].used_at = (u32)port_vblank_count();
    return 1;
}

void CoopBanks_Forget(void) {
    memset(banks, 0, sizeof(banks));
}

void CoopBanks_SetVolume(int level) {
    int i;

    for (i = 0; i < COOP_BANKS; i++) {
        if (banks[i].size != 0) {
            SoundDriver_SetVoiceVolume(FIRST_VOICE + i, (s16)level);
        }
    }
}

/* Loudness and side as Sound_PlayTrackedAt has them for the spells that land */
void CoopBanks_Play(CoopBankKind kind, int number, int sound, const f32 place[3]) {
    const int bank = find(kind, number);
    const f32 dx = place[0] - player_state.position.x, dy = place[1] - player_state.position.y, dz = place[2] - player_state.position.z;
    const f32 distance = sqrtf(dx * dx + dy * dy + dz * dz);
    const f32 side = sinf(atan2f(dx, dz) - player_state.rotation.y);
    int volume;

    if (bank < 0 || sound < 0 || sound >= 0x80 || !(distance < HEARD)) {
        return;
    }
    volume = (int)(sqrtf(1.0f - (distance / HEARD) * (distance / HEARD)) * (f32)game_options[2]);
    volume = volume > 0x7F ? 0x7F : volume;
    if (volume <= 0) {
        return;
    }
    banks[bank].used_at = (u32)port_vblank_count();
    SoundDriver_NoteOn((u32)Sound_NextVoice(2), FIRST_VOICE + bank, 0, (char)sound, NOTE, (char)volume, 0, (char)((side + 1.0f) * 63.0f));
}
