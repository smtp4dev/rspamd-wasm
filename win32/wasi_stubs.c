/*
 * POSIX/network stubs for the single-process wasm32-wasip1 Rspamd scanner.
 *
 * The scanner runs offline inside a WASI sandbox: process management,
 * sockets, DNS and user lookup are intentionally unavailable.  Returning
 * deterministic failures keeps all upper layers safe while core message
 * parsing, regexp rules, Lua and scoring run unchanged.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <pwd.h>
#include <grp.h>
#include <termios.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>

#ifdef sigaction
#undef sigaction
#endif
#ifdef sigemptyset
#undef sigemptyset
#endif
#ifdef sigfillset
#undef sigfillset
#endif
#ifdef pthread_sigmask
#undef pthread_sigmask
#endif

uid_t getuid(void) { return 0; }
uid_t geteuid(void) { return 0; }
gid_t getgid(void) { return 0; }
gid_t getegid(void) { return 0; }
pid_t getppid(void) { return 0; }
pid_t fork(void) { errno = ENOSYS; return -1; }
int execve(const char *path, char *const argv[], char *const envp[]) {
    (void)path; (void)argv; (void)envp; errno = ENOSYS; return -1;
}
int execv(const char *path, char *const argv[]) {
    (void)path; (void)argv; errno = ENOSYS; return -1;
}
int execvp(const char *file, char *const argv[]) {
    (void)file; (void)argv; errno = ENOSYS; return -1;
}
pid_t wait(int *status) { (void)status; errno = ENOSYS; return -1; }
pid_t waitpid(pid_t pid, int *status, int options) {
    (void)pid; (void)status; (void)options; errno = ENOSYS; return -1;
}
int getgroups(int size, gid_t list[]) { (void)size; (void)list; return 0; }
int setuid(uid_t uid) { (void)uid; errno = ENOSYS; return -1; }
int seteuid(uid_t uid) { (void)uid; errno = ENOSYS; return -1; }
int setgid(gid_t gid) { (void)gid; errno = ENOSYS; return -1; }
int setegid(gid_t gid) { (void)gid; errno = ENOSYS; return -1; }
int mkstemp(char *tmpl) { (void)tmpl; errno = ENOSYS; return -1; }
void tzset(void) {}

int getrlimit(int resource, struct rlimit *rlim) {
    (void)resource;
    if (rlim) { rlim->rlim_cur = RLIM_INFINITY; rlim->rlim_max = RLIM_INFINITY; }
    return 0;
}
int setrlimit(int resource, const struct rlimit *rlim) {
    (void)resource; (void)rlim; return 0;
}
int getpriority(int which, id_t who) { (void)which; (void)who; errno = ENOSYS; return -1; }
int setpriority(int which, id_t who, int prio) {
    (void)which; (void)who; (void)prio; errno = ENOSYS; return -1;
}
int tcgetattr(int fd, struct termios *t) { (void)fd; (void)t; errno = ENOTTY; return -1; }
int tcsetattr(int fd, int act, const struct termios *t) {
    (void)fd; (void)act; (void)t; errno = ENOTTY; return -1;
}
void cfmakeraw(struct termios *t) { (void)t; }
speed_t cfgetispeed(const struct termios *t) { (void)t; return 0; }
speed_t cfgetospeed(const struct termios *t) { (void)t; return 0; }
int cfsetispeed(struct termios *t, speed_t speed) { (void)t; (void)speed; return 0; }
int cfsetospeed(struct termios *t, speed_t speed) { (void)t; (void)speed; return 0; }

struct group *getgrnam(const char *name) { (void)name; errno = ENOENT; return NULL; }
struct group *getgrgid(gid_t gid) { (void)gid; errno = ENOENT; return NULL; }
int getgrnam_r(const char *name, struct group *grp, char *buf, size_t buflen,
    struct group **result) {
    (void)name; (void)grp; (void)buf; (void)buflen;
    if (result) *result = NULL;
    return ENOENT;
}

int kill(pid_t pid, int sig) { (void)pid; (void)sig; errno = ENOSYS; return -1; }
int sigaction(int signum, const struct sigaction *act, struct sigaction *oldact) {
    (void)signum; (void)act; (void)oldact; errno = ENOSYS; return -1;
}
int sigemptyset(sigset_t *set) { if (set) memset(set, 0, sizeof(*set)); return 0; }
int sigfillset(sigset_t *set) { if (set) memset(set, 0xff, sizeof(*set)); return 0; }
int sigaddset(sigset_t *set, int signum) {
    (void)set; (void)signum; return 0;
}
int sigprocmask(int how, const sigset_t *set, sigset_t *oldset) {
    (void)how; (void)set; (void)oldset; return 0;
}
int pthread_sigmask(int how, const sigset_t *set, sigset_t *oldset) {
    (void)how; (void)set; (void)oldset; return 0;
}
_Noreturn void pthread_exit(void *retval) { (void)retval; _exit(0); }

int socket(int domain, int type, int protocol) {
    (void)domain; (void)type; (void)protocol; errno = ENOSYS; return -1;
}
int socketpair(int domain, int type, int protocol, int sv[2]) {
    (void)domain; (void)type; (void)protocol; if (sv) { sv[0] = sv[1] = -1; }
    errno = ENOSYS; return -1;
}
int connect(int fd, const struct sockaddr *addr, socklen_t len) {
    (void)fd; (void)addr; (void)len; errno = ENOSYS; return -1;
}
int bind(int fd, const struct sockaddr *addr, socklen_t len) {
    (void)fd; (void)addr; (void)len; errno = ENOSYS; return -1;
}
int listen(int fd, int backlog) { (void)fd; (void)backlog; errno = ENOSYS; return -1; }
int accept(int fd, struct sockaddr *addr, socklen_t *len) {
    (void)fd; (void)addr; (void)len; errno = ENOSYS; return -1;
}
int accept4(int fd, struct sockaddr *addr, socklen_t *len, int flags) {
    (void)fd; (void)addr; (void)len; (void)flags; errno = ENOSYS; return -1;
}
int shutdown(int fd, int how) { (void)fd; (void)how; errno = ENOSYS; return -1; }
ssize_t send(int fd, const void *buf, size_t len, int flags) {
    (void)fd; (void)buf; (void)len; (void)flags; errno = ENOSYS; return -1;
}
ssize_t recv(int fd, void *buf, size_t len, int flags) {
    (void)fd; (void)buf; (void)len; (void)flags; errno = ENOSYS; return -1;
}
ssize_t sendto(int fd, const void *buf, size_t len, int flags,
    const struct sockaddr *addr, socklen_t addrlen) {
    (void)fd; (void)buf; (void)len; (void)flags; (void)addr; (void)addrlen;
    errno = ENOSYS; return -1;
}
ssize_t recvfrom(int fd, void *buf, size_t len, int flags,
    struct sockaddr *addr, socklen_t *addrlen) {
    (void)fd; (void)buf; (void)len; (void)flags; (void)addr; (void)addrlen;
    errno = ENOSYS; return -1;
}
ssize_t sendmsg(int fd, const struct msghdr *msg, int flags) {
    (void)fd; (void)msg; (void)flags; errno = ENOSYS; return -1;
}
ssize_t recvmsg(int fd, struct msghdr *msg, int flags) {
    (void)fd; (void)msg; (void)flags; errno = ENOSYS; return -1;
}
int getsockname(int fd, struct sockaddr *addr, socklen_t *len) {
    (void)fd; (void)addr; (void)len; errno = ENOSYS; return -1;
}
int getpeername(int fd, struct sockaddr *addr, socklen_t *len) {
    (void)fd; (void)addr; (void)len; errno = ENOSYS; return -1;
}
int setsockopt(int fd, int level, int optname, const void *optval, socklen_t optlen) {
    (void)fd; (void)level; (void)optname; (void)optval; (void)optlen;
    errno = ENOSYS; return -1;
}
int getsockopt(int fd, int level, int optname, void *optval, socklen_t *optlen) {
    (void)fd; (void)level; (void)optname; (void)optval; (void)optlen;
    errno = ENOSYS; return -1;
}

static int
wasi_parse_port(const char *service, int *port)
{
	char *end = NULL;
	long v;

	if (service == NULL || service[0] == '\0') {
		*port = 0;
		return 0;
	}
	if (strcmp(service, "http") == 0) {
		*port = 80;
		return 0;
	}
	if (strcmp(service, "smtp") == 0) {
		*port = 25;
		return 0;
	}
	v = strtol(service, &end, 10);
	if (end == service || *end != '\0' || v < 0 || v > 65535) {
		return -1;
	}
	*port = (int)v;
	return 0;
}

static int
wasi_parse_ipv4(const char *node, struct in_addr *out)
{
	unsigned int a, b, c, d;
	char extra;

	if (node == NULL) {
		out->s_addr = htonl(INADDR_ANY);
		return 0;
	}
	if (strcmp(node, "localhost") == 0) {
		out->s_addr = htonl(INADDR_LOOPBACK);
		return 0;
	}
	if (sscanf(node, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 &&
	    a <= 255 && b <= 255 && c <= 255 && d <= 255) {
		out->s_addr = htonl((a << 24) | (b << 16) | (c << 8) | d);
		return 0;
	}
	return -1;
}

int getaddrinfo(const char *node, const char *service,
    const struct addrinfo *hints, struct addrinfo **res) {
	int port = 0;
	int family = AF_INET;
	int socktype = SOCK_STREAM;
	int protocol = IPPROTO_TCP;
	struct in_addr addr;
	struct sockaddr_in *sin;
	struct addrinfo *ai;

	if (res == NULL) {
		return EAI_FAIL;
	}
	*res = NULL;
	if (hints != NULL) {
		if (hints->ai_family != AF_UNSPEC && hints->ai_family != AF_INET) {
			return EAI_FAMILY;
		}
		if (hints->ai_socktype != 0) {
			socktype = hints->ai_socktype;
			if (socktype == SOCK_DGRAM) {
				protocol = IPPROTO_UDP;
			}
		}
	}
	if (wasi_parse_port(service, &port) != 0) {
		return EAI_SERVICE;
	}
	if (wasi_parse_ipv4(node, &addr) != 0) {
		return EAI_NONAME;
	}
	ai = calloc(1, sizeof(*ai));
	sin = calloc(1, sizeof(*sin));
	if (ai == NULL || sin == NULL) {
		free(ai);
		free(sin);
		return EAI_MEMORY;
	}
	sin->sin_family = AF_INET;
	sin->sin_port = htons((unsigned short)port);
	sin->sin_addr = addr;
	ai->ai_family = family;
	ai->ai_socktype = socktype;
	ai->ai_protocol = protocol;
	ai->ai_addrlen = sizeof(*sin);
	ai->ai_addr = (struct sockaddr *)sin;
	ai->ai_canonname = node ? strdup(node) : NULL;
	*res = ai;
	return 0;
}
void freeaddrinfo(struct addrinfo *res) {
	while (res != NULL) {
		struct addrinfo *next = res->ai_next;
		free(res->ai_addr);
		free(res->ai_canonname);
		free(res);
		res = next;
	}
}
const char *gai_strerror(int errcode) {
    switch (errcode) {
    case EAI_FAIL: return "WASI network unavailable";
    case EAI_NONAME: return "name not known";
    case EAI_MEMORY: return "out of memory";
    default: return "getaddrinfo failed";
    }
}
int getnameinfo(const struct sockaddr *sa, socklen_t salen,
    char *host, socklen_t hostlen, char *serv, socklen_t servlen, int flags) {
    (void)sa; (void)salen; (void)host; (void)hostlen; (void)serv; (void)servlen;
    (void)flags; return EAI_FAIL;
}

struct ssl_st;
int SSL_set_fd(struct ssl_st *ssl, int fd) { (void)ssl; (void)fd; errno = ENOSYS; return 0; }

/* Memory-mapping hints used only by optional mmap-backed files. */
int madvise(void *addr, size_t length, int advice) {
    (void)addr; (void)length; (void)advice; return 0;
}
int msync(void *addr, size_t length, int flags) {
    (void)addr; (void)length; (void)flags; return 0;
}
mode_t umask(mode_t mask) { (void)mask; return 0; }

/* Snowball stemming is disabled in the WASI build. */
struct sb_stemmer;
struct sb_stemmer *sb_stemmer_new(const char *algorithm, const char *charenc) {
    (void)algorithm; (void)charenc; return NULL;
}
void sb_stemmer_delete(struct sb_stemmer *stemmer) { (void)stemmer; }
const unsigned char *sb_stemmer_stem(struct sb_stemmer *stemmer,
    const unsigned char *word, int size) {
    (void)stemmer; (void)word; (void)size; return NULL;
}
int sb_stemmer_length(struct sb_stemmer *stemmer) { (void)stemmer; return 0; }

/* Interactive replxx is unavailable inside a WASI command. */
void *replxx_init(void) { return NULL; }
void replxx_history_add(void *instance, const char *line) {
    (void)instance; (void)line;
}
char *replxx_input(void *instance, const char *prompt) {
    (void)instance; (void)prompt; return NULL;
}

/* libarchive external compressor program helpers (no subprocesses on WASI). */
void *__archive_write_program_allocate(const char *program_name) {
    (void)program_name; return NULL;
}
int __archive_write_program_free(void *pdata) { (void)pdata; return -1; }
int __archive_write_program_open(void *filter, void *pdata, const char *program_name) {
    (void)filter; (void)pdata; (void)program_name; return -1;
}
int __archive_write_program_close(void *filter, void *pdata) {
    (void)filter; (void)pdata; return -1;
}
int __archive_write_program_write(void *filter, void *pdata,
    const void *buff, size_t length) {
    (void)filter; (void)pdata; (void)buff; (void)length; return -1;
}
