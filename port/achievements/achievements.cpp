// The port's side of RetroAchievements (port/include/port/achievements.h): the session over the game's memory, the
// disc played, the kept login and the player menu's notices.
#include "port/achievements.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

#include "cJSON.h"
#include "disc_hash.hpp"
#include "port/file_replace.h"
#include "port/host.h"
#include "port/https.hpp"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/player_ui.h"
#include "port/settings.h"
#include "port/version.h"
#include "session.hpp"
#include "util/rc_version.h"

namespace {

using port::achievements::Login;
using port::achievements::Session;
using port::achievements::Stage;
using port::achievements::Status;
using port::achievements::WebAnswer;
using port::achievements::WebRequest;

constexpr int kRequestTimeoutMs = 10000;
constexpr unsigned kNoticeMs = 6000;

const char *test_host() {
    static const char *const host = std::getenv("KF4_RA_HOST");
    return host;
}

// "Holyland/0.5.0 (Linux) rcheevos/12.5.0": the site knows a port by its name, the same on every request
std::string user_agent() {
#if defined(_WIN32)
    const char *system = "Windows";
#elif defined(__APPLE__)
    const char *system = "macOS";
#else
    const char *system = "Linux";
#endif
    return std::string("Holyland/") + (port_version[0] != 0 ? port_version : "0.0.0") + " (" + system +
           ") rcheevos/" RCHEEVOS_VERSION_STRING;
}

// ---- The kept login: <data folder>/retroachievements.json, {"user", "token"} --------------------------------------
std::string login_path() { return std::string(port_data_dir()) + "/retroachievements.json"; }

std::string text_of(const cJSON *document, const char *key) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(document, key);
    return cJSON_IsString(item) ? item->valuestring : "";
}

std::optional<Login> read_login() {
    std::unique_ptr<std::FILE, int (*)(std::FILE *)> file(std::fopen(login_path().c_str(), "rb"), &std::fclose);
    if (file == nullptr)
        return std::nullopt;
    char text[2048];
    const std::size_t length = std::fread(text, 1, sizeof(text), file.get());
    std::unique_ptr<cJSON, void (*)(cJSON *)> document(cJSON_ParseWithLength(text, length), &cJSON_Delete);
    Login login = {text_of(document.get(), "user"), text_of(document.get(), "token")};
    if (login.user.empty() || login.token.empty())
        return std::nullopt;
    return login;
}

void write_login(const Login &login) {
    std::unique_ptr<cJSON, void (*)(cJSON *)> document(cJSON_CreateObject(), &cJSON_Delete);
    cJSON_AddStringToObject(document.get(), "user", login.user.c_str());
    cJSON_AddStringToObject(document.get(), "token", login.token.c_str());
    std::unique_ptr<char, void (*)(void *)> text(cJSON_Print(document.get()), &cJSON_free);
    const std::string temp = login_path() + ".tmp";
    std::FILE *file = text != nullptr ? std::fopen(temp.c_str(), "wb") : nullptr;
    bool written = file != nullptr;
    if (file != nullptr) {
        std::error_code ignored; // (Windows' data folder is the player's alone already)
        std::filesystem::permissions(temp, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                                     ignored);
        written = std::fputs(text.get(), file) >= 0;
        written = std::fclose(file) == 0 && written;
    }
    if (!written || !port_replace_file(temp.c_str(), login_path().c_str()))
        std::fprintf(stderr, "[achievements] the login could not be kept in %s\n", login_path().c_str());
}

void keep_login(const std::optional<Login> &login) {
    if (login) {
        write_login(*login);
        return;
    }
    std::error_code error;
    std::filesystem::remove(login_path(), error);
    if (error)
        std::fprintf(stderr, "[achievements] %s could not be deleted: %s\n", login_path().c_str(),
                     error.message().c_str());
}

// ---- Notices ------------------------------------------------------------------------------------------------------
void notice_earned(const std::string &title, unsigned points) {
    char line[256];
    std::snprintf(line, sizeof(line), port_own_text(OWN_WORD("Achievement earned: %s (%u)")), title.c_str(), points);
    std::fprintf(stderr, "[achievements] earned: %s (%u)\n", title.c_str(), points);
    port_player_ui_notice(line, kNoticeMs);
}

void notice_all_earned() {
    port_player_ui_notice(port_own_text(OWN_WORD("Every achievement earned")), kNoticeMs);
}

// ---- The session, the game's thread's own ---------------------------------------------------------------------------
struct Achievements {
    std::unique_ptr<Session> session; // made at the first vblank with a login, or by signing in; ends with the program
    bool looked_for_login = false;
    std::string user, status; // (what the menu was last given)
};

Achievements &achievements() {
    static Achievements instance;
    return instance;
}

Session &session() {
    std::unique_ptr<Session> &s = achievements().session;
    if (s == nullptr) {
        port::achievements::Hooks hooks;
        hooks.read_memory = &port_achievement_memory;
        hooks.exchange = [agent = user_agent()](const WebRequest &request, const std::function<bool()> &stopped) {
            port::HttpsAnswer answer =
                port::https_exchange(request.url, request.form, agent, kRequestTimeoutMs, stopped);
            return WebAnswer{answer.status, std::move(answer.body)};
        };
        hooks.earned = &notice_earned;
        hooks.all_earned = &notice_all_earned;
        hooks.keep_login = &keep_login;
        s = std::make_unique<Session>(std::move(hooks), port::achievements::played_disc_hash(),
                                      test_host() != nullptr ? test_host() : "");
    }
    return *s;
}

std::string status_text(const Status &status) {
    char line[256];
    switch (status.stage) {
    case Stage::signed_out:
        return {};
    case Stage::signing_in:
    case Stage::loading:
        return port_own_text(OWN_WORD("Signing in..."));
    case Stage::refused:
        return status.said;
    case Stage::sign_in_again:
        return port_own_text(OWN_WORD("Sign in again: RetroAchievements no longer takes the last sign-in."));
    case Stage::no_answer:
        return port_own_text(OWN_WORD("RetroAchievements cannot be reached."));
    case Stage::unknown_disc:
        return port_own_text(OWN_WORD("RetroAchievements does not know this disc."));
    case Stage::playing:
        std::snprintf(line, sizeof(line), port_own_text(OWN_WORD("%u of %u achievements earned")), status.earned,
                      status.total);
        return line;
    }
    return {};
}

} // namespace

int port_achievements_available(void) {
    return port_settings_active() || test_host() != nullptr;
}

void port_achievements_vblank(int game_runs) {
    if (!port_achievements_available())
        return;
    Achievements &a = achievements();
    const std::uint32_t mode = port_host_float_begin(); // (a new thread takes this one's rounding)
    if (!a.looked_for_login) {
        a.looked_for_login = true;
        if (std::optional<Login> login = read_login())
            session().resume(*login);
    }
    if (a.session != nullptr) {
        if (game_runs)
            a.session->frame();
        else
            a.session->idle();
    }
    port_host_float_end(mode);
}

void port_achievements_play_jumped(void) {
    if (achievements().session != nullptr)
        achievements().session->play_jumped();
}

void port_achievements_sign_in(const char *user, const char *password) {
    const std::uint32_t mode = port_host_float_begin();
    session().sign_in(user, password);
    port_host_float_end(mode);
}

void port_achievements_sign_out(void) {
    if (achievements().session != nullptr)
        achievements().session->sign_out();
}

const char *port_achievements_user(void) {
    Achievements &a = achievements();
    a.user = a.session != nullptr ? a.session->user() : "";
    return a.user.c_str();
}

const char *port_achievements_status(void) {
    Achievements &a = achievements();
    a.status = a.session != nullptr ? status_text(a.session->status()) : "";
    return a.status.c_str();
}
