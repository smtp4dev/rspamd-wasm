/* Minimal sys/un.h with a full sockaddr_un layout for wasm32-wasip1. */
#pragma once
#include <sys/socket.h>
#include <string.h>

struct sockaddr_un {
    sa_family_t sun_family;
    char sun_path[108];
};

#ifndef SUN_LEN
#define SUN_LEN(su) (sizeof(sa_family_t) + strlen((su)->sun_path))
#endif
