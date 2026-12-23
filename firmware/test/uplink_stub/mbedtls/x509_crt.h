// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
struct mbedtls_x509_crt { int version; mbedtls_x509_crt *next; };
inline void mbedtls_x509_crt_init(mbedtls_x509_crt *c) { c->version = 0; c->next = nullptr; }
inline void mbedtls_x509_crt_free(mbedtls_x509_crt *) {}
inline int mbedtls_x509_crt_parse(mbedtls_x509_crt *, const unsigned char *, size_t) { return -1; }
inline int mbedtls_x509_crt_get_ca_istrue(const mbedtls_x509_crt *) { return 0; }
