/*
 * Single-process Rspamd scanner entry point for wasm32-wasip1.
 *
 * Reads one RFC 5322 message from stdin, loads a normal Rspamd config/rules
 * tree, runs the regular task pipeline and writes the UCL/JSON verdict to
 * stdout.  Network, DNS, Redis and worker-process facilities are absent under
 * WASI; the scanner is intended to be invoked by the host per message.
 */
#include "config.h"
#include "rspamd.h"
#include "cfg_file.h"
#include "cfg_rcl.h"
#include "lua/lua_common.h"
#include "libserver/protocol.h"
#include "libserver/http/http_private.h"
#include "libserver/task.h"
#include "libserver/dns.h"
#include "libserver/worker_activity.h"
#include "libserver/logger.h"
#include "libstat/stat_api.h"
#include "ucl.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

GHashTable *ucl_vars = NULL;
char **lua_env = NULL;
struct rspamd_main *rspamd_main = NULL;

/* Defined in the generated modules.c linked into rspamd-server. */
extern module_t *modules[];

/* Minimal descriptors for config parsing; no forked workers are started. */
#define WASI_WORKER(_name) { .name = _name, .worker_version = RSPAMD_CUR_WORKER_VERSION, \
    .rspamd_version = RSPAMD_VERSION_NUM, .rspamd_features = RSPAMD_FEATURES }
static worker_t wasi_workers[] = {
	WASI_WORKER("normal"),
	WASI_WORKER("controller"),
	WASI_WORKER("rspamd_proxy"),
	WASI_WORKER("fuzzy"),
};
worker_t *workers[] = { &wasi_workers[0], &wasi_workers[1], &wasi_workers[2],
	&wasi_workers[3], NULL };

static int
scan_read_stdin(unsigned char **out, size_t *out_len)
{
	GByteArray *buf = g_byte_array_new();
	unsigned char chunk[16384];
	size_t n;

	while ((n = fread(chunk, 1, sizeof(chunk), stdin)) > 0) {
		g_byte_array_append(buf, chunk, (guint) n);
	}
	if (ferror(stdin)) {
		g_byte_array_free(buf, TRUE);
		return -1;
	}
	*out_len = buf->len;
	*out = g_malloc0(buf->len + 1);
	if (buf->len > 0) {
		memcpy(*out, buf->data, buf->len);
	}
	g_byte_array_free(buf, TRUE);
	return 0;
}

static char *
scan_read_file(const char *path)
{
	FILE *fp = fopen(path, "rb");
	long sz;
	char *buf;

	if (fp == NULL) {
		return NULL;
	}
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		return NULL;
	}
	sz = ftell(fp);
	if (sz < 0 || sz > 1024 * 1024) {
		fclose(fp);
		return NULL;
	}
	rewind(fp);
	buf = g_malloc((gsize) sz + 1);
	if (fread(buf, 1, (size_t) sz, fp) != (size_t) sz) {
		g_free(buf);
		fclose(fp);
		return NULL;
	}
	buf[sz] = '\0';
	fclose(fp);
	return buf;
}

static gboolean
scan_task_fin(struct rspamd_task *task, void *arg)
{
	gboolean *finished = arg;

	(void) task;
	if (finished) {
		*finished = TRUE;
	}
	return TRUE;
}

static void
scan_add_header(struct rspamd_http_message *msg, const char *name, const char *value)
{
	if (value != NULL && value[0] != '\0') {
		rspamd_http_message_add_header(msg, name, value);
	}
}

int
main(int argc, char **argv)
{
	const char *config_path = RSPAMD_CONFDIR "/rspamd.conf";
	const char *from_addr = "sender@example.com";
	const char *rcpt_addr = "recipient@example.com";
	const char *helo = "localhost";
	const char *ip = "127.0.0.1";
	const char *hostname = "localhost";
	const char *queue_id = NULL;
	const char *dump_config = NULL;
	int i;
	GError *error = NULL;
	struct rspamd_config *cfg;
	struct rspamd_worker *worker;
	struct rspamd_http_message *msg;
	struct rspamd_task *task;
	unsigned char *body = NULL;
	size_t body_len = 0;
	gboolean finished = FALSE;
	int iterations = 0;
	char *json = NULL;
	ucl_object_t *top = NULL;
	struct rspamd_dns_resolver wasi_resolver;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
			config_path = argv[++i];
		}
		else if (strcmp(argv[i], "--from") == 0 && i + 1 < argc) {
			from_addr = argv[++i];
		}
		else if (strcmp(argv[i], "--rcpt") == 0 && i + 1 < argc) {
			rcpt_addr = argv[++i];
		}
		else if (strcmp(argv[i], "--helo") == 0 && i + 1 < argc) {
			helo = argv[++i];
		}
		else if (strcmp(argv[i], "--ip") == 0 && i + 1 < argc) {
			ip = argv[++i];
		}
		else if (strcmp(argv[i], "--hostname") == 0 && i + 1 < argc) {
			hostname = argv[++i];
		}
		else if (strcmp(argv[i], "--queue-id") == 0 && i + 1 < argc) {
			queue_id = argv[++i];
		}
		else if (strcmp(argv[i], "--dump-config") == 0 && i + 1 < argc) {
			dump_config = argv[++i];
		}
		else if (strcmp(argv[i], "--version") == 0) {
			printf("rspamd-wasi-scan %s\n", RVERSION);
			return 0;
		}
		else {
			fprintf(stderr, "rspamd-wasi-scan: unknown argument: %s\n", argv[i]);
			return 2;
		}
	}

	if (dump_config != NULL) {
		/* Reserved for a future config dump helper. */
		(void) dump_config;
	}

	if (scan_read_stdin(&body, &body_len) != 0) {
		fprintf(stderr, "rspamd-wasi-scan: cannot read stdin\n");
		return 1;
	}

	ucl_vars = g_hash_table_new_full(rspamd_strcase_hash,
									 rspamd_strcase_equal, g_free, g_free);
	cfg = rspamd_config_new(RSPAMD_CONFIG_INIT_DEFAULT | RSPAMD_CONFIG_INIT_WIPE_LUA_MEM);
	cfg->libs_ctx = rspamd_init_libs();

	rspamd_main = g_malloc0(sizeof(*rspamd_main));
	rspamd_main->cfg = cfg;
	rspamd_main->pid = 1;
	rspamd_main->type = g_quark_from_static_string("rspamd-wasi-scan");
	rspamd_main->server_pool = rspamd_mempool_new_long_lived(rspamd_mempool_suggest_size(),
															 "rspamd-wasi-scan");
	rspamd_main->stat = rspamd_mempool_alloc0_shared_(rspamd_main->server_pool,
													  sizeof(struct rspamd_stat),
													  RSPAMD_ALIGNOF(struct rspamd_stat),
													  G_STRLOC);
	rspamd_main->logger = rspamd_log_open_emergency(rspamd_main->server_pool,
													RSPAMD_LOG_FLAG_USEC |
													RSPAMD_LOG_FLAG_ENFORCED |
													RSPAMD_LOG_FLAG_RSPAMADM);
	rspamd_log_set_log_level(rspamd_main->logger, G_LOG_LEVEL_WARNING);
	rspamd_main->event_loop = ev_default_loop(rspamd_config_ev_backend_get(cfg));

	g_log_set_default_handler(rspamd_glib_log_function, rspamd_main->logger);
	g_set_printerr_handler(rspamd_glib_printerr_function);

	/* Offline resolver: rspamd_dns_resolver_request returns NULL when r->r is
	 * NULL, giving Lua plugins a valid opaque resolver without any sockets. */
	memset(&wasi_resolver, 0, sizeof(wasi_resolver));
	wasi_resolver.cfg = cfg;
	wasi_resolver.event_loop = rspamd_main->event_loop;
	wasi_resolver.request_timeout = 1.0;
	wasi_resolver.max_retransmits = 1;
	cfg->dns_resolver = &wasi_resolver;

	rspamd_config_post_load(cfg,
							RSPAMD_CONFIG_INIT_LIBS | RSPAMD_CONFIG_INIT_URL |
							RSPAMD_CONFIG_INIT_NO_TLD);

	cfg->compiled_modules = modules;
	cfg->compiled_workers = workers;
	cfg->cfg_name = g_strdup(config_path);

	/* Register worker type quarks before config parsing, as rspamd/rspamadm do. */
	for (worker_t **pworker = workers; *pworker != NULL; pworker++) {
		(void) g_quark_from_static_string((*pworker)->name);
	}

	rspamd_setproctitle("rspamd-wasi-scan");

	if (!rspamd_lua_set_env(cfg->lua_state, ucl_vars, lua_env, &error)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot load lua environment: %s\n",
				error ? error->message : "unknown error");
		g_clear_error(&error);
		return 1;
	}
	rspamd_lua_set_globals(cfg, cfg->lua_state);
	rspamd_redis_pool_config(cfg->redis_pool, cfg, rspamd_main->event_loop);
	rspamd_lua_start_gc(cfg);

	if (!rspamd_config_read(cfg, cfg->cfg_name, NULL, rspamd_main,
							ucl_vars, FALSE, lua_env)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot read config %s\n", cfg->cfg_name);
		return 1;
	}
	if (!cfg->temp_dir) {
		cfg->temp_dir = rspamd_mempool_strdup(cfg->cfg_pool, "/tmp");
	}

	rspamd_lua_post_load_config(cfg);
	if (!rspamd_init_filters(cfg, FALSE, FALSE)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot init filters\n");
		return 1;
	}
	if (!rspamd_config_post_load(cfg, RSPAMD_CONFIG_INIT_SYMCACHE)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot finish config load\n");
		return 1;
	}
	if (!rspamd_symcache_validate(cfg->cache, cfg, FALSE)) {
		fprintf(stderr, "rspamd-wasi-scan: symcache validation failed\n");
		return 1;
	}

	rspamd_stat_init(cfg, rspamd_main->event_loop);

	worker = g_malloc0(sizeof(*worker));
	worker->pid = 1;
	worker->ppid = 0;
	worker->type = g_quark_from_static_string("normal");
	worker->srv = rspamd_main;
	worker->start_time = ev_time();

	msg = rspamd_http_message_from_url("http://localhost/checkv2");
	if (msg == NULL) {
		fprintf(stderr, "rspamd-wasi-scan: cannot create request\n");
		return 1;
	}
	msg->method = HTTP_POST;
	scan_add_header(msg, "From", from_addr);
	scan_add_header(msg, "Rcpt", rcpt_addr);
	scan_add_header(msg, "Helo", helo);
	scan_add_header(msg, "IP", ip);
	scan_add_header(msg, "Hostname", hostname);
	scan_add_header(msg, "Queue-Id", queue_id);

	task = rspamd_task_new(worker, cfg, NULL, cfg->lang_det,
						   rspamd_main->event_loop, FALSE);
	task->resolver = cfg->dns_resolver;
	task->s = rspamd_task_create_session(task, task->task_pool,
										 rspamd_task_fin, NULL,
										 (event_finalizer_t) rspamd_task_free);
	task->fin_callback = scan_task_fin;
	task->fin_arg = &finished;

	if (!rspamd_protocol_handle_request(task, msg)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot handle request: %s\n",
				task->err ? task->err->message : "unknown error");
		return 1;
	}
	if (!rspamd_task_load_message(task, msg, (const char *) body, body_len)) {
		fprintf(stderr, "rspamd-wasi-scan: cannot load message: %s\n",
				task->err ? task->err->message : "unknown error");
		return 1;
	}

	rspamd_task_process(task, RSPAMD_TASK_PROCESS_ALL);
	while (!RSPAMD_TASK_IS_PROCESSED(task) && !finished && iterations < 100000) {
		ev_run(rspamd_main->event_loop, EVRUN_NOWAIT);
		rspamd_task_process(task, RSPAMD_TASK_PROCESS_ALL);
		iterations++;
	}

	top = rspamd_protocol_write_ucl(task, RSPAMD_PROTOCOL_DEFAULT);
	json = ucl_object_emit(top, UCL_EMIT_JSON_COMPACT);
	if (json == NULL) {
		fprintf(stderr, "rspamd-wasi-scan: cannot serialize result\n");
		return 1;
	}
	fputs(json, stdout);
	fputc('\n', stdout);
	fflush(stdout);
	free(json);

	rspamd_http_message_unref(msg);
	rspamd_session_destroy(task->s);
	g_free(worker);
	g_free(body);
	return 0;
}
