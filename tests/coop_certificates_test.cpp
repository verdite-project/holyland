// The network library refuses a service whose certificate the given ones do not vouch for, on every system
// (libdatachannel by itself checks none on Windows: cmake/verdite_online.cmake).
#include <rtc/rtc.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace std::chrono_literals;

// Made for this test alone, for "localhost": they protect nothing
const char *const service_key = R"(-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgtDqsttuQvTEeJw9v
zCzfwtvZZO/Okq91Ca7ZBe1IDlChRANCAATjYac4CIqIMLqe5jh7CGAI/3jRb1bd
1s70UGD9XbKdGf8zb3dZceeY2nMq+1+na2TXEOKU/yzZC/hwhylgnRtd
-----END PRIVATE KEY-----
)";
const char *const service_certificate = R"(-----BEGIN CERTIFICATE-----
MIIBlDCCATugAwIBAgIUAyFZ2LJelNYvdgMbnVLThkzyWLwwCgYIKoZIzj0EAwIw
FDESMBAGA1UEAwwJbG9jYWxob3N0MCAXDTI2MTIyOTA4MDYyMVoYDzIxMjYxMjA1
MDgwNjIxWjAUMRIwEAYDVQQDDAlsb2NhbGhvc3QwWTATBgcqhkjOPQIBBggqhkjO
PQMBBwNCAATjYac4CIqIMLqe5jh7CGAI/3jRb1bd1s70UGD9XbKdGf8zb3dZceeY
2nMq+1+na2TXEOKU/yzZC/hwhylgnRtdo2kwZzAdBgNVHQ4EFgQUj6hhyaEEQE/f
p1RAljhCTVKMJO0wHwYDVR0jBBgwFoAUj6hhyaEEQE/fp1RAljhCTVKMJO0wDwYD
VR0TAQH/BAUwAwEB/zAUBgNVHREEDTALgglsb2NhbGhvc3QwCgYIKoZIzj0EAwID
RwAwRAIgGzUz/+OVoEIZuQdRvl0c5wUCRtpoCn3EF7ymXuVIfN8CIDpQco+HTH/R
BzgGrCtweKSD3X6blU32aByDCA6VJyLG
-----END CERTIFICATE-----
)";
const char *const another_certificate = R"(-----BEGIN CERTIFICATE-----
MIIBlTCCATugAwIBAgIUBEp0x2IrxsttU4CsJekgqqgyRVQwCgYIKoZIzj0EAwIw
FDESMBAGA1UEAwwJbG9jYWxob3N0MCAXDTI2MTIyOTA4MDYyMVoYDzIxMjYxMjA1
MDgwNjIxWjAUMRIwEAYDVQQDDAlsb2NhbGhvc3QwWTATBgcqhkjOPQIBBggqhkjO
PQMBBwNCAATbvdpN+riSVQHKh1FaKrAcSP9LxFHQMWrESeC7VFNRIM0WJbBkxzq0
GjRe+3Zh1yjvBQ6JZyWopetyaULw4Xnlo2kwZzAdBgNVHQ4EFgQUWnMtgAw+dGT0
Pm5Af1SKXGHQgVEwHwYDVR0jBBgwFoAUWnMtgAw+dGT0Pm5Af1SKXGHQgVEwDwYD
VR0TAQH/BAUwAwEB/zAUBgNVHREEDTALgglsb2NhbGhvc3QwCgYIKoZIzj0EAwID
SAAwRQIgdR5x0kVMlwy1ibTA4SdsxIyWakS6+HZcBHsmG8CPrwkCIQCxpI2DrLmP
WC4QThikQ58BDkWiZ07FSwHUbgviMyAc4A==
-----END CERTIFICATE-----
)";

bool opens(std::uint16_t port, const std::string &trusted) {
    rtc::WebSocket::Configuration config;
    config.caCertificatePemFile = trusted;
    rtc::WebSocket socket(config);
    auto ended = std::make_shared<std::promise<bool>>();
    auto told = std::make_shared<std::once_flag>();
    socket.onOpen([=] { std::call_once(*told, [&] { ended->set_value(true); }); });
    socket.onError([=](const std::string &) { std::call_once(*told, [&] { ended->set_value(false); }); });
    socket.onClosed([=] { std::call_once(*told, [&] { ended->set_value(false); }); });
    auto result = ended->get_future();
    socket.open("wss://localhost:" + std::to_string(port) + "/");
    const bool open = result.wait_for(20s) == std::future_status::ready && result.get();
    socket.resetCallbacks();
    socket.close();
    return open;
}

} // namespace

int main() {
    rtc::WebSocketServer::Configuration config;
    config.port = 0; // (any free one)
    config.enableTls = true;
    config.bindAddress = "127.0.0.1";
    config.certificatePemFile = service_certificate;
    config.keyPemFile = service_key;
    rtc::WebSocketServer service(config);
    std::vector<std::shared_ptr<rtc::WebSocket>> clients; // (the service's thread alone touches it)
    service.onClient([&](std::shared_ptr<rtc::WebSocket> client) { clients.push_back(std::move(client)); });

    const bool right = opens(service.port(), service_certificate), wrong = opens(service.port(), another_certificate);
    std::printf("the certificate trusted: %s; another trusted: %s\n", right ? "opens" : "REFUSED", wrong ? "OPENS" : "refused");
    std::fflush(stdout);
    // Nothing is taken down. The one refused may have left while a thread of the library's still signs its handshake, with a key that
    // only the service and its connections own; the library has no way to wait for that. (The game is never the service.)
    std::_Exit(right && !wrong ? 0 : 1);
}
