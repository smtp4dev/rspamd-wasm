/* WASI stub for libarchive external-program filters (no fork/exec support). */
#define __LIBARCHIVE_BUILD 1
#include "filter_fork.h"

int
__archive_create_child(const char *cmd, int *child_stdin, int *child_stdout,
    pid_t *out_child)
{
    (void)cmd;
    if (child_stdin) *child_stdin = -1;
    if (child_stdout) *child_stdout = -1;
    if (out_child) *out_child = 0;
    return -1;
}

void
__archive_check_child(int in, int out)
{
    (void)in;
    (void)out;
}
