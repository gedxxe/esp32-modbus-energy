// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#define MBEDTLS_ERR_NET_RECV_FAILED -0x004C
#define MBEDTLS_ERR_NET_SEND_FAILED -0x004E
// The test plays the socket. Without a function, every byte arrives at once.
extern "C" {
extern int (*testSocketRead)();
extern int (*testSocketWrite)();
int __wrap_mbedtls_net_recv(void *, unsigned char *, size_t);
int __wrap_mbedtls_net_send(void *, const unsigned char *, size_t);
#ifndef TEST_NO_SOCKET
int (*testSocketRead)() = nullptr;
int (*testSocketWrite)() = nullptr;
int __real_mbedtls_net_recv(void *, unsigned char *, size_t size) { return testSocketRead ? testSocketRead() : int(size); }
int __real_mbedtls_net_send(void *, const unsigned char *, size_t size) { return testSocketWrite ? testSocketWrite() : int(size); }
#endif
}
