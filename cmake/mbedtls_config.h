/* What co-op's Mbed TLS has beyond its defaults (cmake/verdite_online.cmake), read after mbedtls_config.h */
#define MBEDTLS_SSL_DTLS_SRTP
#ifndef _WIN32 /* (each connection has its own state there; the library's few shared ones are PSA's) */
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_PTHREAD
#endif
