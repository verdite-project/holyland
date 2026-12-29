// (port/root_certificates.hpp)
#include "port/root_certificates.hpp"

#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#include <wincrypt.h>
#elif defined(__APPLE__)
#include <Security/Security.h>
#else
#include <filesystem>
#endif

namespace port {
namespace {

#if defined(_WIN32) || defined(__APPLE__)
constexpr char base64_digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void add_pem(std::string &out, const unsigned char *der, std::size_t size) {
    out += "-----BEGIN CERTIFICATE-----\n";
    for (std::size_t at = 0; at < size; at += 3) {
        const std::size_t left = size - at;
        const unsigned long bits = static_cast<unsigned long>(der[at]) << 16 | (left > 1 ? der[at + 1] << 8 : 0) | (left > 2 ? der[at + 2] : 0);
        out += base64_digits[bits >> 18 & 63];
        out += base64_digits[bits >> 12 & 63];
        out += left > 1 ? base64_digits[bits >> 6 & 63] : '=';
        out += left > 2 ? base64_digits[bits & 63] : '=';
        if (at % 48 == 45)
            out += '\n';
    }
    out += "\n-----END CERTIFICATE-----\n";
}
#endif

#if defined(_WIN32)
std::string system_certificates() {
    std::string pem;
    const HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT");
    if (store == nullptr)
        return pem;
    for (const CERT_CONTEXT *each = nullptr; (each = CertEnumCertificatesInStore(store, each)) != nullptr;)
        if (each->dwCertEncodingType & X509_ASN_ENCODING)
            add_pem(pem, each->pbCertEncoded, each->cbCertEncoded);
    CertCloseStore(store, 0);
    return pem;
}
#elif defined(__APPLE__)
std::string system_certificates() {
    std::string pem;
    CFArrayRef anchors = nullptr;
    if (SecTrustCopyAnchorCertificates(&anchors) != errSecSuccess || anchors == nullptr)
        return pem;
    for (CFIndex i = 0; i < CFArrayGetCount(anchors); ++i) {
        const auto certificate = static_cast<SecCertificateRef>(const_cast<void *>(CFArrayGetValueAtIndex(anchors, i)));
        if (const CFDataRef der = SecCertificateCopyData(certificate)) {
            add_pem(pem, CFDataGetBytePtr(der), static_cast<std::size_t>(CFDataGetLength(der)));
            CFRelease(der);
        }
    }
    CFRelease(anchors);
    return pem;
}
#else
// Each distribution keeps them in one file, not all in the same place
std::string system_certificates() {
    for (const char *path : {
             "/etc/ssl/certs/ca-certificates.crt",                // Debian, Ubuntu, Arch, SteamOS, Gentoo, Fedora 44
             "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", // Fedora, RHEL
             "/etc/pki/tls/certs/ca-bundle.crt",                  // the same, older
             "/etc/ssl/ca-bundle.pem",                            // openSUSE
             "/etc/ssl/cert.pem",                                 // Alpine, Void
         }) {
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error))
            return path;
    }
    return {};
}
#endif

} // namespace

std::string root_certificates() {
    const char *named = std::getenv("SSL_CERT_FILE");
    return named != nullptr && named[0] != '\0' ? named : system_certificates();
}

} // namespace port
