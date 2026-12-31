/* GameCube-shaped controllers that say they are another kind: port/include/port/gamecube_pad.h */
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "port/gamecube_pad.h"

#define TYPE_FIELD "type:gamecube,"

/* What a field of the mapping is on a GameCube controller, by its name up to the colon */
static const struct {
    const char *xbox, *gamecube;
} renamed[] = {{"b", "x"}, {"x", "b"}, {"leftstick", "misc3"}, {"rightstick", "misc4"}};

static const char *gamecube_name(const char *name, size_t length) {
    for (size_t i = 0; i < sizeof(renamed) / sizeof(renamed[0]); i++) {
        if (strlen(renamed[i].xbox) == length && strncmp(renamed[i].xbox, name, length) == 0) {
            return renamed[i].gamecube;
        }
    }
    return NULL;
}

typedef struct {
    char *out;
    size_t size, used; /* used == size: it did not fit */
} Writer;

static void put(Writer *w, const char *text, size_t length) {
    if (w->used + length >= w->size) {
        w->used = w->size;
        return;
    }
    memcpy(w->out + w->used, text, length);
    w->used += length;
    w->out[w->used] = '\0';
}

int gamecube_pad_mapping(const char *mapping, char *out, size_t size) {
    Writer w = {out, size, 0};
    const char *guid_end = mapping != NULL ? strchr(mapping, ',') : NULL;
    const char *name_end = guid_end != NULL ? strchr(guid_end + 1, ',') : NULL;
    const char *field;

    if (name_end == NULL || strstr(mapping, TYPE_FIELD) != NULL) {
        return 0;
    }
    put(&w, mapping, (size_t)(name_end + 1 - mapping));
    for (field = name_end + 1; *field != '\0';) {
        size_t length = strcspn(field, ",");
        const char *colon = memchr(field, ':', length);
        size_t name = colon != NULL ? (size_t)(colon - field) : length;
        const char *other = gamecube_name(field, name);

        if (length > 0 && !(name == 4 && strncmp(field, "type", 4) == 0)) {
            put(&w, other != NULL ? other : field, other != NULL ? strlen(other) : name);
            put(&w, field + name, length - name);
            put(&w, ",", 1);
        }
        field += length + (field[length] == ',');
    }
    put(&w, TYPE_FIELD, strlen(TYPE_FIELD));
    return w.used < w.size;
}

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>

/* The names these controllers' USB devices give, by maker */
static const struct {
    uint16_t vendor;
    const wchar_t *product;
} known[] = {{0x2dc8, L"8BitDo GC Gamepad"}};

/* Every USB device connected with these numbers gives this name (with another controller of the same numbers there
   too, which is which cannot be told: then neither) */
static int all_named(uint16_t vendor, uint16_t product, const wchar_t *name) {
    SDL_hid_device_info *devices;
    int found = 0, others = 0;

    if (SDL_hid_init() != 0) {
        return 0;
    }
    /* (its gamepad interface is the system's: the name is on its other ones, which SDL leaves out unless asked) */
    SDL_SetHint(SDL_HINT_HIDAPI_ENUMERATE_ONLY_CONTROLLERS, "0");
    devices = SDL_hid_enumerate(vendor, product);
    SDL_ResetHint(SDL_HINT_HIDAPI_ENUMERATE_ONLY_CONTROLLERS);
    for (const SDL_hid_device_info *d = devices; d != NULL; d = d->next) {
        if (d->product_string != NULL && wcscmp(d->product_string, name) == 0) {
            found = 1;
        } else {
            others = 1;
        }
    }
    SDL_hid_free_enumeration(devices);
    SDL_hid_exit();
    return found && !others;
}

/* The name a controller of this maker gives if it is one of these, or NULL */
static const wchar_t *known_name(uint16_t vendor) {
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (known[i].vendor == vendor) {
            return known[i].product;
        }
    }
    return NULL;
}

/* Whether nothing is left to look for: it has its mapping, is another controller, or is gone */
static int settled(SDL_JoystickID id) {
    const uint16_t vendor = SDL_GetGamepadVendorForID(id);
    const wchar_t *name = known_name(vendor);
    char mapped[1024];
    char *mapping;
    int done = 1;

    if (name == NULL) {
        return 1;
    }
    mapping = SDL_GetGamepadMappingForID(id);
    if (gamecube_pad_mapping(mapping, mapped, sizeof(mapped))) {
        done = all_named(vendor, SDL_GetGamepadProductForID(id), name);
        if (done && !SDL_SetGamepadMapping(id, mapped)) {
            fprintf(stderr, "[port] SDL: %s; the GameCube controller keeps its Xbox buttons\n", SDL_GetError());
        } else if (done) {
            fprintf(stderr, "[port] %s is a GameCube controller\n", SDL_GetGamepadNameForID(id));
        }
    }
    SDL_free(mapping);
    return done;
}

/* The controllers whose name has not been found yet. Each look takes some milliseconds, so they are few and further
   apart each time: 0.1, 0.3, 0.7, 1.5, 3.1 and 6.3 s after it connected. */
#define FIRST_LOOK_MS 100u
#define LAST_WAIT_MS 3200u
static struct {
    SDL_JoystickID id; /* 0: a free place */
    uint64_t next_ms;
    uint32_t wait_ms;
} unnamed[4];

void port_gamecube_pad_connected(uint32_t joystick) {
    int place = -1;

    for (int i = 0; i < (int)(sizeof(unnamed) / sizeof(unnamed[0])); i++) {
        if (unnamed[i].id == joystick) {
            return;
        }
        if (unnamed[i].id == 0) {
            place = i;
        }
    }
    if (settled(joystick) || place < 0) {
        return;
    }
    unnamed[place].id = joystick;
    unnamed[place].wait_ms = FIRST_LOOK_MS;
    unnamed[place].next_ms = SDL_GetTicks() + FIRST_LOOK_MS;
}

void port_gamecube_pad_poll(void) {
    const uint64_t now = SDL_GetTicks();

    for (size_t i = 0; i < sizeof(unnamed) / sizeof(unnamed[0]); i++) {
        if (unnamed[i].id == 0 || now < unnamed[i].next_ms) {
            continue;
        }
        unnamed[i].wait_ms *= 2;
        unnamed[i].next_ms = now + unnamed[i].wait_ms;
        if (settled(unnamed[i].id) || unnamed[i].wait_ms > LAST_WAIT_MS) {
            unnamed[i].id = 0;
        }
    }
}
#endif
