/* WASI stubs for GLib gspawn (no fork/exec support on wasm32-wasip1). */
#include "config.h"
#include "glibconfig.h"
#include "gspawn.h"
#include "gspawn-private.h"
#include <errno.h>
#include <pwd.h>
#include <iconv.h>

iconv_t
iconv_open(const char *tocode, const char *fromcode)
{
    (void)tocode; (void)fromcode;
    errno = EINVAL;
    return (iconv_t)-1;
}

size_t
iconv(iconv_t cd, char **inbuf, size_t *inbytesleft, char **outbuf,
    size_t *outbytesleft)
{
    (void)cd; (void)inbuf; (void)inbytesleft; (void)outbuf; (void)outbytesleft;
    errno = ENOSYS;
    return (size_t)-1;
}

int
iconv_close(iconv_t cd)
{
    (void)cd;
    return -1;
}

/* kill() is provided centrally by wasi_stubs.c. */

gboolean
g_spawn_sync_impl(const gchar *working_directory, gchar **argv, gchar **envp,
    GSpawnFlags flags, GSpawnChildSetupFunc child_setup, gpointer user_data,
    gchar **standard_output, gchar **standard_error, gint *wait_status,
    GError **error)
{
    (void)working_directory; (void)argv; (void)envp; (void)flags;
    (void)child_setup; (void)user_data; (void)standard_output;
    (void)standard_error; (void)wait_status;
    g_set_error_literal(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
        "Spawning processes is not supported in the WASI build");
    return FALSE;
}

gboolean
g_spawn_async_with_pipes_and_fds_impl(const gchar *working_directory,
    const gchar *const *argv, const gchar *const *envp, GSpawnFlags flags,
    GSpawnChildSetupFunc child_setup, gpointer user_data,
    gint stdin_fd, gint stdout_fd, gint stderr_fd,
    const gint *source_fds, const gint *target_fds, gsize n_fds,
    GPid *child_pid_out, gint *stdin_pipe_out, gint *stdout_pipe_out,
    gint *stderr_pipe_out, GError **error)
{
    (void)working_directory; (void)argv; (void)envp; (void)flags;
    (void)child_setup; (void)user_data; (void)stdin_fd; (void)stdout_fd;
    (void)stderr_fd; (void)source_fds; (void)target_fds; (void)n_fds;
    (void)child_pid_out; (void)stdin_pipe_out; (void)stdout_pipe_out;
    (void)stderr_pipe_out;
    g_set_error_literal(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
        "Spawning processes is not supported in the WASI build");
    return FALSE;
}

gboolean
g_spawn_check_wait_status_impl(gint wait_status, GError **error)
{
    (void)wait_status;
    g_set_error_literal(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
        "Process exit statuses are not supported in the WASI build");
    return FALSE;
}

void
g_spawn_close_pid_impl(GPid pid)
{
    (void)pid;
}

GQuark
g_spawn_error_quark(void)
{
    return g_quark_from_static_string("g-exec-error-quark");
}

int
getpwnam_r(const char *name, struct passwd *pwd, char *buf, size_t buflen,
    struct passwd **result)
{
    (void)name; (void)pwd; (void)buf; (void)buflen;
    if (result) *result = NULL;
    return ENOSYS;
}

struct passwd *
getpwuid(uid_t uid)
{
    (void)uid;
    return NULL;
}

struct passwd *
getpwnam(const char *name)
{
    (void)name;
    return NULL;
}
