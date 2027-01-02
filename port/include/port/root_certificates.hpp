// The certificates this computer trusts, for the TLS built into the game (co-op's; https.hpp uses the system's own).
#pragma once

#include <string>

namespace port {

// A PEM file's name, or the certificates' PEM text itself (Windows, macOS: from the system's store); empty: none found.
// SSL_CERT_FILE names another. Any thread.
std::string root_certificates();

} // namespace port
