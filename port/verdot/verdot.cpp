// Mods' scripts (port/include/port/verdot.h): libverdot loaded, run on a fiber of its own, and the one function the
// scripts reach the game by. The game's thread, but for the watchdog's.
#include "port/verdot.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

#include "gdextension_interface.h"
#include "port/content.h"
#include "port/own_text.h"
extern "C" {
#include "port/mods.h"
#include "port/platform.h"
#include "port/player_ui.h"
#include "port/settings.h"
}
#include "mod_choices.hpp"
#include "mod_sounds.hpp"
#include "scripts_project.hpp"

namespace fs = std::filesystem;
using port::verdot::utf8_path;

namespace {

constexpr std::size_t kStackBytes = (8u << 20) - (64u << 10); // a fiber slot's whole stack: Godot's deepest is ~5.4 MB
constexpr int kEventArgs = 4;
constexpr const char *kMainScript = "res://addons/verdot/holyland/api/scripts_main.gd";
#ifdef _WIN32
constexpr const char *kLibrary = "libverdot.dll";
#else
constexpr const char *kLibrary = "libverdot.so";
#endif

// GDExtension's Variant: 24 bytes in this build, room for a build with doubles
struct Variant {
    alignas(16) unsigned char bytes[40];
};
struct StringName {
    void *opaque;
};
struct GodotString {
    void *opaque;
};

// The library's functions we use, from its get_proc_address
struct Godot {
    void *library = nullptr;
    GDExtensionObjectPtr (*create)(int, char **, GDExtensionInitializationFunction) = nullptr;
    void (*destroy)(GDExtensionObjectPtr) = nullptr;
    void (*stop_scripts)(int) = nullptr; // third_party/verdot/runtime/patches
    GDExtensionInterfaceGetProcAddress proc = nullptr;
    GDExtensionClassLibraryPtr token = nullptr;
    GDExtensionObjectPtr instance = nullptr;
    Variant loop{}; // the scripts' main loop (scripts_main.gd)

    GDExtensionInterfaceVariantCall call = nullptr;
    GDExtensionInterfaceVariantNewNil nil = nullptr;
    GDExtensionInterfaceVariantDestroy destroy_variant = nullptr;
    GDExtensionInterfaceVariantGetType type_of = nullptr;
    GDExtensionInterfaceGetVariantFromTypeConstructor from_type = nullptr;
    GDExtensionInterfaceGetVariantToTypeConstructor to_type = nullptr;
    GDExtensionInterfaceVariantGetPtrDestructor destructor = nullptr;
    GDExtensionInterfaceStringNameNewWithLatin1Chars string_name = nullptr;
    GDExtensionInterfaceStringNewWithUtf8CharsAndLen2 string_new = nullptr;
    GDExtensionInterfaceStringToUtf8Chars string_utf8 = nullptr;
    GDExtensionInterfaceGlobalGetSingleton singleton = nullptr;
    GDExtensionInterfaceCallableCustomCreate2 callable_new = nullptr;
};

Godot godot;
PortFiber *godot_fiber, *caller;
std::function<void()> job;
bool in_scripts;       // on the Godot fiber now: an event the scripts cause is not told to them
bool loaded_pending;   // LOADED is told once the player is in play, when the game is whole again: before the map and the frame are
bool watching;         // --verdot-watch
std::vector<port::verdot::ModFolder> script_mods;
fs::path run_folder, api_folder;
fs::file_time_type::duration newest_script{}; // (the newest script's time, from the clock's epoch)
int frames_to_look = 60;
std::map<std::string, StringName> names;

// ---- The watchdog (its own thread) -----------------------------------------------------------------------------
std::atomic<long long> call_started_ms{0}; // 0: no call under way
std::atomic<bool> watchdog_running{false};
std::thread watchdog;
std::mutex watchdog_lock;
std::condition_variable watchdog_wake;

long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// (the watchdog's thread) stops a call that runs too long, at its next loop
void watch_calls() {
    std::unique_lock<std::mutex> lock(watchdog_lock);
    long long stopped = 0; // the call (by its start) stopped last
    while (watchdog_running.load()) {
        watchdog_wake.wait_for(lock, std::chrono::milliseconds(100));
        long long started = call_started_ms.load();
        if (started != 0 && started != stopped && now_ms() - started > PORT_VERDOT_STUCK_MS) {
            std::fprintf(stderr, "[verdot] a script ran for %d s: stopped\n", PORT_VERDOT_STUCK_MS / 1000);
            godot.stop_scripts(1);
            stopped = started;
        }
    }
}

// ---- The fiber ---------------------------------------------------------------------------------------------------
void fiber_main(void *) {
    for (;;) {
        job();
        port_fiber_switch(godot_fiber, caller);
    }
}

void on_godot_fiber(std::function<void()> what) {
    job = std::move(what);
    caller = port_fiber_running();
    in_scripts = true;
    call_started_ms.store(now_ms());
    port_fiber_switch(caller, godot_fiber);
    call_started_ms.store(0);
    if (godot.stop_scripts != nullptr) {
        godot.stop_scripts(0);
    }
    in_scripts = false;
}

// ---- Variants ---------------------------------------------------------------------------------------------------
template <typename T> T proc(const char *name) {
    return reinterpret_cast<T>(godot.proc(name));
}

const StringName *name_of(const char *name) {
    auto it = names.find(name);
    if (it == names.end()) {
        StringName made{};
        godot.string_name(&made, name, 0);
        it = names.emplace(name, made).first;
    }
    return &it->second;
}

Variant from_int(int64_t number) {
    Variant v;
    godot.from_type(GDEXTENSION_VARIANT_TYPE_INT)(&v, &number);
    return v;
}

Variant from_text(const std::string &text) {
    GodotString string{};
    Variant v;
    godot.string_new(&string, text.data(), static_cast<GDExtensionInt>(text.size()));
    godot.from_type(GDEXTENSION_VARIANT_TYPE_STRING)(&v, &string);
    godot.destructor(GDEXTENSION_VARIANT_TYPE_STRING)(&string);
    return v;
}

std::string text_of(GDExtensionConstVariantPtr v) {
    GodotString string{};
    godot.to_type(GDEXTENSION_VARIANT_TYPE_STRING)(&string, const_cast<GDExtensionVariantPtr>(v));
    std::string text(static_cast<std::size_t>(godot.string_utf8(&string, nullptr, 0)), '\0');
    godot.string_utf8(&string, text.data(), static_cast<GDExtensionInt>(text.size()));
    godot.destructor(GDEXTENSION_VARIANT_TYPE_STRING)(&string);
    return text;
}

// A method of the scripts' main loop; its result (destroy it)
Variant call_loop(const char *method, const std::vector<Variant> &args) {
    std::vector<GDExtensionConstVariantPtr> pointers;
    for (const Variant &a : args) {
        pointers.push_back(&a);
    }
    Variant result;
    GDExtensionCallError error{};
    godot.call(&godot.loop, name_of(method), pointers.data(), static_cast<GDExtensionInt>(pointers.size()), &result, &error);
    if (error.error != GDEXTENSION_CALL_OK) {
        std::fprintf(stderr, "[verdot] the scripts' %s could not be called (%d)\n", method, static_cast<int>(error.error));
        godot.nil(&result);
    }
    return result;
}

void call_loop_only(const char *method, std::vector<Variant> args) {
    Variant result = call_loop(method, args);
    godot.destroy_variant(&result);
    for (Variant &a : args) {
        godot.destroy_variant(&a);
    }
}

PortVerdotValue number_value(PortVerdotType type, int64_t number) {
    PortVerdotValue value{};
    value.type = type;
    value.number = number;
    return value;
}

PortVerdotValue text_value(const char *text) {
    PortVerdotValue value{};
    value.type = PORT_VERDOT_TEXT;
    value.text = text;
    return value;
}

// ---- What the scripts may ask: the program's own, then the game's (port_verdot_function_tables) ----------------
const char *ask_log(const PortVerdotValue *args, int count, PortVerdotValue *) {
    if (count != 1 || args[0].type != PORT_VERDOT_TEXT) {
        return "log takes a text";
    }
    std::fprintf(stderr, "[verdot] %s\n", args[0].text);
    return nullptr;
}

const char *ask_notice(const PortVerdotValue *args, int count, PortVerdotValue *) {
    if (count != 2 || args[0].type != PORT_VERDOT_TEXT || args[1].type != PORT_VERDOT_FLOAT) {
        return "notice takes a text and seconds";
    }
    double seconds = args[1].real < 0.5 ? 0.5 : args[1].real > 60 ? 60 : args[1].real;
    port_player_ui_notice(args[0].text, static_cast<unsigned>(seconds * 1000));
    return nullptr;
}

const char *ask_item_name(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    if (count != 1 || args[0].type != PORT_VERDOT_INT) {
        return "item_name takes an item's number";
    }
    static std::string name; // (good during the call)
    const char *mods = args[0].number >= 0 && args[0].number < port_content_item_limit()
                           ? port_content_item_name(static_cast<int>(args[0].number)) : nullptr;
    name = mods != nullptr ? mods : std::to_string(args[0].number);
    *result = text_value(name.c_str());
    return nullptr;
}

const char *ask_item_number(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    if (count != 1 || args[0].type != PORT_VERDOT_TEXT) {
        return "item_number takes an item's name";
    }
    *result = number_value(PORT_VERDOT_INT, port_content_item_number(args[0].text));
    return nullptr;
}

// (scripts_main.gd) a behaviour of the mod's turned off: the player told, in their language
const char *ask_turned_off(const PortVerdotValue *args, int count, PortVerdotValue *) {
    if (count != 1 || args[0].type != PORT_VERDOT_TEXT) {
        return "turned_off takes a mod's id";
    }
    const PortMod *mod = port_mods_by_id(args[0].text);
    std::string line = port_own_format("A script of %s stopped after %d errors.", mod != nullptr ? mod->name : args[0].text,
                                       PORT_VERDOT_ERRORS_OFF);
    port_player_ui_notice(line.c_str(), 6000);
    return nullptr;
}

// (scripts_main.gd, after a behaviour that failed) the rest of the call runs, and has the time a call has
const char *ask_resume(const PortVerdotValue *, int count, PortVerdotValue *) {
    godot.stop_scripts(0);
    call_started_ms.store(now_ms());
    return count == 0 ? nullptr : "resume takes nothing";
}

constexpr PortVerdotFunction kProgramFunctions[] = {
    {"log", ask_log},
    {"resume", ask_resume},
    {"turned_off", ask_turned_off},
    {"notice", ask_notice},
    {"item_name", ask_item_name},
    {"item_number", ask_item_number},
};

const PortVerdotFunction *function_named(const std::string &name) {
    for (const PortVerdotFunction &f : kProgramFunctions) {
        if (name == f.name) {
            return &f;
        }
    }
    for (const auto &functions : {port::verdot::kChoiceFunctions, port::verdot::kSoundFunctions}) {
        for (const PortVerdotFunction &f : functions) {
            if (name == f.name) {
                return &f;
            }
        }
    }
    for (const PortVerdotFunction *const *table = port_verdot_function_tables; *table != nullptr; table++) {
        for (const PortVerdotFunction *f = *table; f->name != nullptr; f++) {
            if (name == f->name) {
                return f;
            }
        }
    }
    return nullptr;
}

PortVerdotValue value_of(GDExtensionConstVariantPtr v, std::string &text) {
    PortVerdotValue value{};
    switch (godot.type_of(v)) {
    case GDEXTENSION_VARIANT_TYPE_BOOL: {
        GDExtensionBool b = 0;
        godot.to_type(GDEXTENSION_VARIANT_TYPE_BOOL)(&b, const_cast<GDExtensionVariantPtr>(v));
        value = number_value(PORT_VERDOT_BOOL, b ? 1 : 0);
        break;
    }
    case GDEXTENSION_VARIANT_TYPE_INT:
        value.type = PORT_VERDOT_INT;
        godot.to_type(GDEXTENSION_VARIANT_TYPE_INT)(&value.number, const_cast<GDExtensionVariantPtr>(v));
        break;
    case GDEXTENSION_VARIANT_TYPE_FLOAT:
        value.type = PORT_VERDOT_FLOAT;
        godot.to_type(GDEXTENSION_VARIANT_TYPE_FLOAT)(&value.real, const_cast<GDExtensionVariantPtr>(v));
        break;
    case GDEXTENSION_VARIANT_TYPE_STRING:
    case GDEXTENSION_VARIANT_TYPE_STRING_NAME:
        text = text_of(v);
        value = text_value(text.c_str());
        break;
    case GDEXTENSION_VARIANT_TYPE_VECTOR3: {
        float xyz[3] = {0.0f, 0.0f, 0.0f}; // (Godot's real_t: float in Holyland's build)
        godot.to_type(GDEXTENSION_VARIANT_TYPE_VECTOR3)(xyz, const_cast<GDExtensionVariantPtr>(v));
        value.type = PORT_VERDOT_VECTOR3;
        std::memcpy(value.vector, xyz, sizeof(xyz));
        break;
    }
    default:
        break; // (NIL: what the game's functions take nothing else as)
    }
    return value;
}

void put_result(const PortVerdotValue &value, GDExtensionVariantPtr to) {
    switch (value.type) {
    case PORT_VERDOT_BOOL: {
        GDExtensionBool b = value.number != 0;
        godot.from_type(GDEXTENSION_VARIANT_TYPE_BOOL)(to, &b);
        break;
    }
    case PORT_VERDOT_INT: {
        int64_t n = value.number;
        godot.from_type(GDEXTENSION_VARIANT_TYPE_INT)(to, &n);
        break;
    }
    case PORT_VERDOT_FLOAT: {
        double d = value.real;
        godot.from_type(GDEXTENSION_VARIANT_TYPE_FLOAT)(to, &d);
        break;
    }
    case PORT_VERDOT_TEXT: {
        Variant v = from_text(value.text != nullptr ? value.text : "");
        std::memcpy(to, &v, sizeof(v));
        break;
    }
    case PORT_VERDOT_VECTOR3: {
        float xyz[3] = {value.vector[0], value.vector[1], value.vector[2]};
        godot.from_type(GDEXTENSION_VARIANT_TYPE_VECTOR3)(to, xyz);
        break;
    }
    case PORT_VERDOT_NIL:
        break; // (r_return is Nil already)
    }
}

// (the Godot fiber) host.call("name", args...): the game's functions run in the EE's float mode, as its code does
void host_call(void *, const GDExtensionConstVariantPtr *args, GDExtensionInt count, GDExtensionVariantPtr result,
               GDExtensionCallError *error) {
    constexpr int kMostArgs = 8;
    *error = GDExtensionCallError{GDEXTENSION_CALL_OK, 0, 0}; // (Godot leaves it as it was)
    if (count < 1 || count > kMostArgs + 1) {
        error->error = GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
        return;
    }
    std::string name = text_of(args[0]);
    const PortVerdotFunction *function = function_named(name);
    if (function == nullptr) {
        std::fprintf(stderr, "[verdot] the game has no function \"%s\" for scripts\n", name.c_str());
        error->error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
        return;
    }
    std::string texts[kMostArgs];
    PortVerdotValue values[kMostArgs];
    for (GDExtensionInt i = 1; i < count; i++) {
        values[i - 1] = value_of(args[i], texts[i - 1]);
    }
    PortVerdotValue answer{};
    uint32_t host_mode = port_host_float_begin();
    port_host_float_end(port_ee_mxcsr());
    const char *problem = function->call(values, static_cast<int>(count - 1), &answer);
    port_host_float_end(host_mode);
    if (problem != nullptr) {
        std::fprintf(stderr, "[verdot] %s: %s\n", name.c_str(), problem);
        error->error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
        return;
    }
    put_result(answer, result);
}

// ---- Loading ------------------------------------------------------------------------------------------------------
fs::path program_folder() {
#ifdef _WIN32
    wchar_t path[MAX_PATH * 4];
    DWORD length = GetModuleFileNameW(nullptr, path, sizeof(path) / sizeof(path[0]));
    return length > 0 && length < sizeof(path) / sizeof(path[0]) ? fs::path(path).parent_path() : fs::path();
#else
    std::error_code error;
    fs::path exe = fs::read_symlink("/proc/self/exe", error);
    return error ? fs::path() : exe.parent_path();
#endif
}

void *open_library(const fs::path &path) {
#ifdef _WIN32
    void *library = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (library == nullptr) {
        std::fprintf(stderr, "[verdot] %s cannot be loaded (%lu)\n", path.string().c_str(), GetLastError());
    }
    return library;
#else
    void *library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
        std::fprintf(stderr, "[verdot] %s\n", dlerror());
    }
    return library;
#endif
}

void *symbol(const char *name) {
#ifdef _WIN32
    return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(godot.library), name));
#else
    return dlsym(godot.library, name);
#endif
}

void no_level(void *, GDExtensionInitializationLevel) {}

GDExtensionBool on_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr token, GDExtensionInitialization *init) {
    godot.proc = get;
    godot.token = token;
    init->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE;
    init->initialize = no_level;
    init->deinitialize = no_level;
    return 1;
}

bool find_functions() {
    godot.call = proc<GDExtensionInterfaceVariantCall>("variant_call");
    godot.nil = proc<GDExtensionInterfaceVariantNewNil>("variant_new_nil");
    godot.destroy_variant = proc<GDExtensionInterfaceVariantDestroy>("variant_destroy");
    godot.type_of = proc<GDExtensionInterfaceVariantGetType>("variant_get_type");
    godot.from_type = proc<GDExtensionInterfaceGetVariantFromTypeConstructor>("get_variant_from_type_constructor");
    godot.to_type = proc<GDExtensionInterfaceGetVariantToTypeConstructor>("get_variant_to_type_constructor");
    godot.destructor = proc<GDExtensionInterfaceVariantGetPtrDestructor>("variant_get_ptr_destructor");
    godot.string_name = proc<GDExtensionInterfaceStringNameNewWithLatin1Chars>("string_name_new_with_latin1_chars");
    godot.string_new = proc<GDExtensionInterfaceStringNewWithUtf8CharsAndLen2>("string_new_with_utf8_chars_and_len2");
    godot.string_utf8 = proc<GDExtensionInterfaceStringToUtf8Chars>("string_to_utf8_chars");
    godot.singleton = proc<GDExtensionInterfaceGlobalGetSingleton>("global_get_singleton");
    godot.callable_new = proc<GDExtensionInterfaceCallableCustomCreate2>("callable_custom_create2");
    return godot.call && godot.nil && godot.destroy_variant && godot.type_of && godot.from_type && godot.to_type &&
           godot.destructor && godot.string_name && godot.string_new && godot.string_utf8 && godot.singleton && godot.callable_new;
}

// (the Godot fiber) the instance made and started, its main loop given the host function and the mods' scripts
bool start_godot() {
    std::string project = run_folder.string();
    std::vector<std::string> words = {"holyland", "--headless", "--no-header", "--disable-crash-handler", "--fixed-fps", "60",
                                      "--path", project, "--script", kMainScript};
    std::vector<char *> argv;
    for (std::string &w : words) {
        argv.push_back(w.data());
    }
    argv.push_back(nullptr);
    godot.instance = godot.create(static_cast<int>(words.size()), argv.data(), on_init);
    if (godot.instance == nullptr || !find_functions()) {
        std::fprintf(stderr, "[verdot] Godot did not start\n");
        return false;
    }
    Variant instance;
    godot.from_type(GDEXTENSION_VARIANT_TYPE_OBJECT)(&instance, static_cast<void *>(&godot.instance));
    Variant started;
    GDExtensionCallError error{};
    godot.call(&instance, name_of("start"), nullptr, 0, &started, &error);
    godot.destroy_variant(&started);
    GDExtensionObjectPtr engine = godot.singleton(name_of("Engine"));
    Variant engine_variant;
    godot.from_type(GDEXTENSION_VARIANT_TYPE_OBJECT)(&engine_variant, static_cast<void *>(&engine));
    godot.call(&engine_variant, name_of("get_main_loop"), nullptr, 0, &godot.loop, &error);
    if (error.error != GDEXTENSION_CALL_OK || godot.type_of(&godot.loop) != GDEXTENSION_VARIANT_TYPE_OBJECT) {
        std::fprintf(stderr, "[verdot] the scripts' main loop did not start\n");
        return false;
    }
    GDExtensionCallableCustomInfo2 info{};
    info.token = godot.token;
    info.call_func = host_call;
    struct {
        alignas(8) unsigned char bytes[16];
    } callable{};
    godot.callable_new(&callable, &info);
    Variant host;
    godot.from_type(GDEXTENSION_VARIANT_TYPE_CALLABLE)(&host, &callable);
    godot.destructor(GDEXTENSION_VARIANT_TYPE_CALLABLE)(&callable);
    call_loop_only("set_host", {host});
    return true;
}

// What content.json gives behaviours to: scripts_main.gd's function that takes one, and content.h's answers
struct WithBehaviours {
    const char *add; // (number, name, mod, script's path)
    int (*limit)(void);
    const char *(*behaviour)(int number); // "<mod>/<path>", NULL: none
    const char *(*name)(int number);      // a mod's own's, NULL: the game's (then its number)
};
const char *by_number(int) { // (a map object has only its number)
    return nullptr;
}
constexpr WithBehaviours kWithBehaviours[] = {
    {"add_item", port_content_item_limit, port_content_item_behaviour, port_content_item_name},
    {"add_creature", port_content_creature_limit, port_content_creature_behaviour, port_content_creature_name},
    {"add_magic", port_content_magic_limit, port_content_magic_behaviour, port_content_magic_name},
    {"add_object", port_mods_object_limit, port_mods_object_behaviour, by_number},
};

bool scripts_run_for(std::string_view mod) {
    return std::any_of(script_mods.begin(), script_mods.end(), [&](const port::verdot::ModFolder &m) { return m.id == mod; });
}

// (the Godot fiber) the mods, their items', creatures', magic's and map objects' behaviours, then start
void give_scripts() {
    for (const port::verdot::ModFolder &mod : script_mods) {
        const PortMod *m = port_mods_by_id(mod.id.c_str());
        std::string main = m != nullptr && m->script[0] ? "res://mods/" + mod.id + "/" + m->script : "";
        call_loop_only("add_mod", {from_text(mod.id), from_text(main)});
    }
    for (const WithBehaviours &with : kWithBehaviours) {
        for (int number = 0; number < with.limit(); number++) {
            const char *behaviour = with.behaviour(number);
            const char *slash = behaviour != nullptr ? std::strchr(behaviour, '/') : nullptr;
            if (slash == nullptr || !scripts_run_for(std::string_view(behaviour, slash))) {
                continue;
            }
            const char *name = with.name(number);
            call_loop_only(with.add, {from_int(number), from_text(name != nullptr ? name : std::to_string(number)),
                                      from_text(std::string(behaviour, slash)),
                                      from_text("res://mods/" + std::string(behaviour))});
        }
    }
    call_loop_only("start", {});
}

fs::file_time_type newest_in(const std::vector<port::verdot::ModFolder> &mods) {
    fs::file_time_type newest = fs::file_time_type::min(); // (not {}: the clock's epoch may come after today)
    for (const port::verdot::ModFolder &mod : mods) {
        std::error_code error;
        for (fs::recursive_directory_iterator it(mod.folder, error), end; !error && it != end; it.increment(error)) {
            const fs::path &p = it->path();
            if (port::verdot::is_copied(p)) {
                newest = std::max(newest, it->last_write_time(error));
            }
        }
    }
    return newest;
}

// Once a second with --verdot-watch: scripts changed on disk copied and reloaded
void look_for_changes() {
    if (!watching || --frames_to_look > 0) {
        return;
    }
    frames_to_look = 60;
    fs::file_time_type newest = newest_in(script_mods);
    if (newest.time_since_epoch() == newest_script) {
        return;
    }
    newest_script = newest.time_since_epoch();
    port::verdot::ScriptsProject project = port::verdot::make_scripts_project(run_folder, api_folder, script_mods);
    for (const std::string &problem : project.problems) {
        std::fprintf(stderr, "[verdot] %s\n", problem.c_str());
    }
    std::fprintf(stderr, "[verdot] scripts changed: reloaded\n");
    on_godot_fiber([] { call_loop_only("reload", {}); });
}

// (the Godot fiber) scripts_main.gd's event(); its answer when that is a whole number, else `otherwise`
int64_t tell_event(PortVerdotEvent event, const int64_t *args, int count, int64_t otherwise) {
    std::vector<Variant> values = {from_int(event)};
    for (int i = 0; i < count; i++) {
        values.push_back(from_int(args[i]));
    }
    Variant result = call_loop("event", values);
    std::string text;
    PortVerdotValue answer = value_of(&result, text);
    godot.destroy_variant(&result);
    for (Variant &v : values) {
        godot.destroy_variant(&v);
    }
    return answer.type == PORT_VERDOT_INT ? answer.number : otherwise;
}

// (the Godot fiber) the mods' keys pressed since the last frame
void tell_key_presses() {
    port::verdot::take_key_presses(script_mods, [](const std::string &mod, const std::string &key) {
        call_loop_only("key_pressed", {from_text(mod), from_text(key)});
    });
}

// (the Godot fiber) a frame of Godot's own: its deferred calls
void step_godot() {
    Variant instance, ignored;
    GDExtensionCallError error{};
    godot.from_type(GDEXTENSION_VARIANT_TYPE_OBJECT)(&instance, static_cast<void *>(&godot.instance));
    godot.call(&instance, name_of("iteration"), nullptr, 0, &ignored, &error);
    godot.destroy_variant(&ignored);
}

} // namespace

extern "C" {

void port_verdot_watch_scripts(void) {
    watching = true;
}

int port_verdot_start(void) {
    for (int i = 0; i < port_mods_count(); i++) {
        const PortMod *m = port_mods_get(i);
        if (m->applied && (m->has_scripts || m->has_story)) {
            script_mods.push_back({m->id, utf8_path(m->folder)});
        }
    }
    if (script_mods.empty()) {
        return 0;
    }
    fs::path program = program_folder();
    api_folder = program / "verdot";
    run_folder = utf8_path(port_data_dir()) / "verdot" / "run";
    port::verdot::ScriptsProject project = port::verdot::make_scripts_project(run_folder, api_folder, script_mods);
    for (const std::string &problem : project.problems) {
        std::fprintf(stderr, "[verdot] %s\n", problem.c_str());
    }
    std::erase_if(script_mods, [&](const port::verdot::ModFolder &m) {
        return std::find(project.mods.begin(), project.mods.end(), m.id) == project.mods.end();
    });
    if (script_mods.empty()) {
        return 0;
    }
    const char *chosen = std::getenv("KF4_VERDOT_LIB");
    godot.library = open_library(chosen != nullptr ? utf8_path(chosen) : program / kLibrary);
    if (godot.library == nullptr) {
        script_mods.clear();
        return 0;
    }
    godot.create = reinterpret_cast<decltype(godot.create)>(symbol("libgodot_create_godot_instance"));
    godot.destroy = reinterpret_cast<decltype(godot.destroy)>(symbol("libgodot_destroy_godot_instance"));
    godot.stop_scripts = reinterpret_cast<decltype(godot.stop_scripts)>(symbol("verdot_stop_scripts"));
    auto no_leak_reports = reinterpret_cast<void (*)(void)>(symbol("verdot_no_leak_reports"));
    if (godot.create == nullptr || godot.destroy == nullptr || godot.stop_scripts == nullptr || no_leak_reports == nullptr) {
        std::fprintf(stderr, "[verdot] %s is not Verdot's Godot (third_party/verdot/runtime/patches)\n", kLibrary);
        script_mods.clear();
        return 0;
    }
    no_leak_reports();
    godot_fiber = port_fiber_create_host(kStackBytes, fiber_main, nullptr);
    watchdog_running.store(true);
    watchdog = std::thread(watch_calls);
    long long started = now_ms();
    bool ok = false;
    on_godot_fiber([&ok] {
        ok = start_godot();
        if (ok) {
            give_scripts();
        }
    });
    if (!ok) {
        port_verdot_stop();
        return 0;
    }
    newest_script = newest_in(script_mods).time_since_epoch();
    std::fprintf(stderr, "[verdot] %zu mods' scripts started in %lld ms\n", script_mods.size(), now_ms() - started);
    return 1;
}

void port_verdot_event(PortVerdotEvent event, const int64_t *args, int count) {
    port_verdot_ask(event, args, count, 0);
}

int64_t port_verdot_ask(PortVerdotEvent event, const int64_t *args, int count, int64_t otherwise) {
    if (godot.instance == nullptr || in_scripts || event < 0 || event >= PORT_VERDOT_EVENT_COUNT || count > kEventArgs) {
        return otherwise;
    }
    if (event == PORT_VERDOT_FRAME) {
        look_for_changes();
    }
    int64_t answer = otherwise;
    on_godot_fiber([event, args, count, &answer] {
        if (loaded_pending && (event == PORT_VERDOT_FRAME || event == PORT_VERDOT_MAP_ENTERED)) { // (the first told in play)
            loaded_pending = false;
            tell_event(PORT_VERDOT_LOADED, nullptr, 0, 0);
        }
        if (event == PORT_VERDOT_FRAME) {
            tell_key_presses();
        }
        answer = tell_event(event, args, count, answer);
        if (event == PORT_VERDOT_FRAME) {
            step_godot();
        }
    });
    return answer;
}

char *port_verdot_save_json(void) {
    if (godot.instance == nullptr || in_scripts) {
        return nullptr;
    }
    std::string json;
    on_godot_fiber([&json] {
        Variant result = call_loop("save_json", {});
        json = text_of(&result);
        godot.destroy_variant(&result);
    });
    char *copy = static_cast<char *>(std::malloc(json.size() + 1));
    if (copy != nullptr) {
        std::memcpy(copy, json.c_str(), json.size() + 1);
    }
    return copy;
}

void port_verdot_load_json(const char *json) {
    if (godot.instance == nullptr || in_scripts) {
        return;
    }
    port::verdot::stop_mod_sounds();
    std::string text = json != nullptr ? json : "";
    on_godot_fiber([&text] { call_loop_only("load_json", {from_text(text)}); });
    loaded_pending = true;
}

void port_verdot_stop(void) {
    if (godot.instance != nullptr) {
        on_godot_fiber([] {
            call_loop_only("stop", {});
            for (auto &[name, string_name] : names) {
                godot.destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME)(&string_name);
            }
            names.clear();
            godot.destroy_variant(&godot.loop);
            godot.destroy(godot.instance);
        });
        godot.instance = nullptr;
    }
    if (watchdog.joinable()) {
        watchdog_running.store(false);
        watchdog_wake.notify_all();
        watchdog.join();
    }
    script_mods.clear();
}

} // extern "C"
