/* Minimal grp.h for wasm32-wasip1. */
#pragma once
#include <sys/types.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct group {
    char *gr_name;
    char *gr_passwd;
    gid_t gr_gid;
    char **gr_mem;
};

struct group *getgrnam(const char *name);
struct group *getgrgid(gid_t gid);
int getgrnam_r(const char *name, struct group *grp, char *buf, size_t buflen,
    struct group **result);
int getgrgid_r(gid_t gid, struct group *grp, char *buf, size_t buflen,
    struct group **result);

#ifdef __cplusplus
}
#endif
