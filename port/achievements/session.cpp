#include "session.hpp"

#include <cstdio>

#include "rc_client.h"
#include "rc_error.h"
#include "web_worker.hpp"

namespace port::achievements {

namespace {

constexpr unsigned kFramesBeforeAgain = 60 * 60; // (no answer: tried again after about a minute)

} // namespace

class Session::Impl {
public:
    Impl(Hooks hooks, std::string disc_hash, const std::string &host)
        : hooks_(std::move(hooks)), disc_hash_(std::move(disc_hash)), worker_(std::make_unique<WebWorker>(hooks_.exchange)),
          client_(rc_client_create(&Impl::read_memory, &Impl::server_call)) {
        if (client_ == nullptr)
            return; // (no memory: every call below does nothing)
        rc_client_set_hardcore_enabled(client_, 0); // (the site's rule for ports; on by default)
        rc_client_set_userdata(client_, this);
        rc_client_set_event_handler(client_, &Impl::event);
        rc_client_enable_logging(client_, RC_CLIENT_LOG_LEVEL_WARN, &Impl::log);
        rc_client_set_allow_background_memory_reads(client_, 0); // (the game's memory is the caller's thread's)
        if (!host.empty())
            rc_client_set_host(client_, host.c_str());
    }

    ~Impl() {
        worker_->stop(); // (its last answers are the client's, which may ask again)
        if (client_ != nullptr)
            rc_client_destroy(client_);
    }

    void sign_in(const std::string &user, const std::string &password) {
        if (client_ == nullptr)
            return;
        sign_out_client();
        kept_.reset();
        status_ = {Stage::signing_in, 0, 0, {}};
        rc_client_begin_login_with_password(client_, user.c_str(), password.c_str(), &Impl::signed_in, this);
    }

    void resume(const Login &login) {
        if (client_ == nullptr)
            return;
        sign_out_client();
        kept_ = login;
        status_ = {Stage::signing_in, 0, 0, {}};
        rc_client_begin_login_with_token(client_, login.user.c_str(), login.token.c_str(), &Impl::signed_in, this);
    }

    void sign_out() {
        sign_out_client();
        kept_.reset();
        status_ = {};
        hooks_.keep_login(std::nullopt);
    }

    void frame() {
        take_answers();
        if (client_ != nullptr)
            rc_client_do_frame(client_);
    }

    void idle() {
        take_answers();
        if (client_ != nullptr)
            rc_client_idle(client_);
    }

    void play_jumped() {
        if (client_ != nullptr)
            rc_client_reset(client_);
    }

    std::string user() const {
        const rc_client_user_t *user = client_ != nullptr ? rc_client_get_user_info(client_) : nullptr;
        return user != nullptr ? user->display_name : kept_ ? kept_->user : std::string();
    }

    Status status() const {
        Status now = status_;
        if (now.stage == Stage::playing) {
            rc_client_user_game_summary_t summary = {};
            rc_client_get_user_game_summary(client_, &summary);
            now.earned = summary.num_unlocked_achievements;
            now.total = summary.num_promoted_achievements;
        }
        return now;
    }

private:
    static Impl *of(rc_client_t *client) { return static_cast<Impl *>(rc_client_get_userdata(client)); }

    static std::uint32_t RC_CCONV read_memory(std::uint32_t address, std::uint8_t *to, std::uint32_t bytes,
                                              rc_client_t *client) {
        return of(client)->hooks_.read_memory(address, to, bytes);
    }

    static void RC_CCONV server_call(const rc_api_request_t *request, rc_client_server_callback_t callback,
                                     void *callback_data, rc_client_t *client) {
        WebRequest asked = {request->url, request->post_data != nullptr ? request->post_data : ""};
        of(client)->worker_->ask(std::move(asked), [callback, callback_data](const WebAnswer &answer) {
            rc_api_server_response_t response = {};
            response.body = answer.body.c_str();
            response.body_length = answer.body.size();
            response.http_status_code = answer.status != 0 ? answer.status : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
            callback(&response, callback_data);
        });
    }

    // (what the site or the library says goes to the log; it holds no login)
    static void RC_CCONV log(const char *message, const rc_client_t *) {
        std::fprintf(stderr, "[achievements] %s\n", message);
    }

    static void RC_CCONV event(const rc_client_event_t *event, rc_client_t *client) {
        const Hooks &hooks = of(client)->hooks_;
        if (event->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED)
            hooks.earned(event->achievement->title, event->achievement->points);
        else if (event->type == RC_CLIENT_EVENT_GAME_COMPLETED)
            hooks.all_earned();
        else if (event->type == RC_CLIENT_EVENT_SERVER_ERROR)
            std::fprintf(stderr, "[achievements] %s: %s\n", event->server_error->api, event->server_error->error_message);
        else if (event->type == RC_CLIENT_EVENT_DISCONNECTED)
            std::fprintf(stderr, "[achievements] the site cannot be reached; what is earned is sent when it can\n");
    }

    static void RC_CCONV signed_in(int result, const char *error, rc_client_t *client, void *self) {
        Impl &impl = *static_cast<Impl *>(self);
        if (result == RC_ABORTED)
            return; // (signed out, or in again, meanwhile)
        const rc_client_user_t *user = result == RC_OK ? rc_client_get_user_info(client) : nullptr;
        if (user != nullptr) {
            impl.kept_ = Login{user->username, user->token};
            impl.hooks_.keep_login(impl.kept_);
            impl.load();
            return;
        }
        const bool login_refused =
            result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN || result == RC_ACCESS_DENIED;
        if (impl.kept_ && login_refused) {
            impl.kept_.reset();
            impl.hooks_.keep_login(std::nullopt);
            impl.status_ = {Stage::sign_in_again, 0, 0, {}};
            return;
        }
        // (a login that was good and is not refused: the site is out of order, an error page in place of an answer)
        impl.fail(impl.kept_ || result == RC_NO_RESPONSE ? Stage::no_answer : Stage::refused, error);
    }

    void load() {
        status_ = {Stage::loading, 0, 0, {}};
        rc_client_begin_load_game(client_, disc_hash_.c_str(), &Impl::loaded, this);
    }

    static void RC_CCONV loaded(int result, const char *error, rc_client_t *client, void *self) {
        Impl &impl = *static_cast<Impl *>(self);
        if (result == RC_ABORTED)
            return;
        if (result != RC_OK) {
            impl.fail(result == RC_NO_GAME_LOADED ? Stage::unknown_disc : Stage::no_answer, error);
            return;
        }
        impl.status_ = {Stage::playing, 0, 0, {}};
        const Status now = impl.status();
        std::fprintf(stderr, "[achievements] %s: %u of %u earned\n", rc_client_get_game_info(client)->title, now.earned,
                     now.total);
    }

    void fail(Stage stage, const char *error) {
        status_ = {stage, 0, 0, error != nullptr ? error : ""};
        frames_to_again_ = kFramesBeforeAgain; // (the library has logged why)
    }

    void take_answers() {
        worker_->take_answers();
        // (only a login that was good before is tried again by itself)
        if (status_.stage == Stage::no_answer && kept_ && --frames_to_again_ == 0)
            resume(Login(*kept_));
    }

    void sign_out_client() {
        if (client_ != nullptr) {
            rc_client_unload_game(client_);
            rc_client_logout(client_);
        }
    }

    const Hooks hooks_;
    const std::string disc_hash_;
    std::unique_ptr<WebWorker> worker_;
    rc_client_t *client_; // (ours: made in the constructor, destroyed in the destructor)
    std::optional<Login> kept_;
    Status status_;
    unsigned frames_to_again_ = 0;
};

Session::Session(Hooks hooks, std::string disc_hash, const std::string &host)
    : impl_(std::make_unique<Impl>(std::move(hooks), std::move(disc_hash), host)) {}
Session::~Session() = default;
void Session::sign_in(const std::string &user, const std::string &password) { impl_->sign_in(user, password); }
void Session::resume(const Login &login) { impl_->resume(login); }
void Session::sign_out() { impl_->sign_out(); }
void Session::frame() { impl_->frame(); }
void Session::idle() { impl_->idle(); }
void Session::play_jumped() { impl_->play_jumped(); }
std::string Session::user() const { return impl_->user(); }
Status Session::status() const { return impl_->status(); }

} // namespace port::achievements
