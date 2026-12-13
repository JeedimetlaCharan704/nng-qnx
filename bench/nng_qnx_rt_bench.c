#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include <nng/nng.h>

typedef struct {
    const char *name;
    const char *url;
    int         iters;
    size_t      msg_size;
    int         policy;
    int         prio;
    int         cpu_hog;
    int         init_at_prio;
} bench_cfg;

typedef struct {
    double min_us;
    double p50_us;
    double p95_us;
    double p99_us;
    double p999_us;
    double max_us;
    double mean_us;
    double total_sec;
    double msg_per_sec;
} bench_stats;

static atomic_int g_hog_stop = 0;

static void *
cpu_hog_thread(void *arg)
{
    (void) arg;
    volatile uint64_t sink = 0;
    while (!atomic_load_explicit(&g_hog_stop, memory_order_relaxed)) {
        for (int i = 0; i < 10000; i++) {
            sink += (uint64_t) i * 2654435761ULL;
        }
    }
    return (void *) (uintptr_t) sink;
}

static int
cmp_double(const void *a, const void *b)
{
    double da = *(const double *) a;
    double db = *(const double *) b;
    return (da > db) - (da < db);
}

static double
percentile(const double *sorted, int n, double p)
{
    double idx = (p / 100.0) * (double) (n - 1);
    int    lo  = (int) idx;
    int    hi  = lo + 1;
    if (hi >= n) {
        return sorted[n - 1];
    }
    double frac = idx - (double) lo;
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

typedef struct {
    nng_socket sock;
    atomic_int stop;
    int        policy;
    int        prio;
} rep_ctx;

static void *
rep_worker(void *arg)
{
    rep_ctx *ctx = (rep_ctx *) arg;
    if (ctx->policy >= 0) {
        struct sched_param sp = { .sched_priority = ctx->prio };
        (void) pthread_setschedparam(pthread_self(), ctx->policy, &sp);
    }
    for (;;) {
        nng_msg *msg = NULL;
        nng_err  rv  = nng_recvmsg(ctx->sock, &msg, 0);
        if (rv != NNG_OK) {
            break;
        }
        rv = nng_sendmsg(ctx->sock, msg, 0);
        if (rv != NNG_OK) {
            nng_msg_free(msg);
            break;
        }
    }
    return NULL;
}

static int
run_bench(const bench_cfg *cfg, uint64_t cps, bench_stats *out)
{
    struct sched_param orig_sp;
    int                orig_policy = SCHED_OTHER;
    (void) pthread_getschedparam(pthread_self(), &orig_policy, &orig_sp);

    if (cfg->init_at_prio && cfg->policy >= 0) {
        struct sched_param sp = { .sched_priority = cfg->prio };
        (void) pthread_setschedparam(pthread_self(), cfg->policy, &sp);
    }
    nng_init_params init_p = { 0 };
    if (nng_init(&init_p) != NNG_OK) {
        fprintf(stderr, "nng_init failed\n");
        return -1;
    }

    nng_socket rep = NNG_SOCKET_INITIALIZER;
    nng_socket req = NNG_SOCKET_INITIALIZER;
    nng_err    rv;

    if ((rv = nng_rep0_open(&rep)) != NNG_OK) {
        fprintf(stderr, "rep open failed: %s\n", nng_strerror(rv));
        nng_fini();
        return -1;
    }
    if ((rv = nng_req0_open(&req)) != NNG_OK) {
        nng_socket_close(rep);
        nng_fini();
        fprintf(stderr, "req open failed: %s\n", nng_strerror(rv));
        return -1;
    }

    if ((rv = nng_listen(rep, cfg->url, NULL, 0)) != NNG_OK) {
        fprintf(stderr, "listen(%s) failed: %s\n", cfg->url, nng_strerror(rv));
        nng_socket_close(req);
        nng_socket_close(rep);
        nng_fini();
        return -1;
    }

    rep_ctx rctx = { .sock = rep, .stop = 0, .policy = cfg->policy, .prio = cfg->prio };
    pthread_t rthr;
    if (pthread_create(&rthr, NULL, rep_worker, &rctx) != 0) {
        nng_socket_close(req);
        nng_socket_close(rep);
        nng_fini();
        return -1;
    }

    if ((rv = nng_dial(req, cfg->url, NULL, 0)) != NNG_OK) {
        fprintf(stderr, "dial(%s) failed: %s\n", cfg->url, nng_strerror(rv));
        nng_socket_close(req);
        nng_socket_close(rep);
        pthread_join(rthr, NULL);
        nng_fini();
        return -1;
    }

    /* Set client thread scheduling policy */
    if (cfg->policy >= 0) {
        struct sched_param sp = { .sched_priority = cfg->prio };
        if (pthread_setschedparam(pthread_self(), cfg->policy, &sp) != 0) {
            fprintf(stderr, "warn: pthread_setschedparam(%d, %d): %s\n",
                cfg->policy, cfg->prio, strerror(errno));
        }
    }

    /* Optional background CPU contention threads at lower priority */
    pthread_t hogs[2];
    int       hog_count = cfg->cpu_hog ? 2 : 0;
    atomic_store(&g_hog_stop, 0);
    for (int i = 0; i < hog_count; i++) {
        if (pthread_create(&hogs[i], NULL, cpu_hog_thread, NULL) == 0) {
            struct sched_param hsp = { .sched_priority = 10 };
            (void) pthread_setschedparam(hogs[i], SCHED_RR, &hsp);
        }
    }

    uint8_t *payload = malloc(cfg->msg_size);
    double  *samples = malloc((size_t) cfg->iters * sizeof(double));
    if (!payload || !samples) {
        free(payload);
        free(samples);
        return -1;
    }
    memset(payload, 0xA5, cfg->msg_size);

    /* Warmup */
    for (int i = 0; i < 100; i++) {
        nng_msg *m = NULL;
        nng_msg_alloc(&m, cfg->msg_size);
        memcpy(nng_msg_body(m), payload, cfg->msg_size);
        nng_sendmsg(req, m, 0);
        nng_msg *rm = NULL;
        if (nng_recvmsg(req, &rm, 0) == NNG_OK) {
            nng_msg_free(rm);
        }
    }

    uint64_t t_start = ClockCycles();
    double   sum     = 0.0;
    int      actual  = 0;
    for (int i = 0; i < cfg->iters; i++) {
        nng_msg *m = NULL;
        nng_msg_alloc(&m, cfg->msg_size);
        memcpy(nng_msg_body(m), payload, cfg->msg_size);

        uint64_t t0 = ClockCycles();
        rv          = nng_sendmsg(req, m, 0);
        if (rv != NNG_OK) {
            nng_msg_free(m);
            break;
        }
        nng_msg *rm = NULL;
        rv          = nng_recvmsg(req, &rm, 0);
        uint64_t t1 = ClockCycles();
        if (rv != NNG_OK) {
            break;
        }
        nng_msg_free(rm);

        double us  = ((double) (t1 - t0) * 1e6) / (double) cps;
        samples[actual++] = us;
        sum += us;
    }
    uint64_t t_end = ClockCycles();

    atomic_store(&g_hog_stop, 1);
    for (int i = 0; i < hog_count; i++) {
        pthread_join(hogs[i], NULL);
    }
    (void) pthread_setschedparam(pthread_self(), orig_policy, &orig_sp);

    nng_socket_close(req);
    nng_socket_close(rep);
    pthread_join(rthr, NULL);
    nng_fini();

    if (actual == 0) {
        free(payload);
        free(samples);
        return -1;
    }
    qsort(samples, (size_t) actual, sizeof(double), cmp_double);
    out->min_us      = samples[0];
    out->p50_us      = percentile(samples, actual, 50.0);
    out->p95_us      = percentile(samples, actual, 95.0);
    out->p99_us      = percentile(samples, actual, 99.0);
    out->p999_us     = percentile(samples, actual, 99.9);
    out->max_us      = samples[actual - 1];
    out->mean_us     = sum / (double) actual;
    out->total_sec   = (double) (t_end - t_start) / (double) cps;
    out->msg_per_sec = (double) actual / out->total_sec;

    free(payload);
    free(samples);
    return 0;
}

int
main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *json_path = (argc > 1) ? argv[1] : NULL;
    struct utsname uts;
    uname(&uts);
    uint64_t cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;

    /* Probe NNG version once */
    nng_init_params init_p = { 0 };
    if (nng_init(&init_p) != NNG_OK) {
        fprintf(stderr, "nng_init failed\n");
        return 1;
    }
    const char *nng_ver = nng_version();
    nng_fini();

    const bench_cfg suite[] = {
        { "inproc_idle",          "inproc://rt_bench_idle",     5000, 64, SCHED_OTHER, 10, 0, 0 },
        { "inproc_load_sched_rr", "inproc://rt_bench_load_rr",  1000, 64, SCHED_RR,    10, 1, 0 },
        { "inproc_load_fifo_app", "inproc://rt_bench_load_f1",  1000, 64, SCHED_FIFO,  25, 1, 0 },
        { "inproc_load_fifo_all", "inproc://rt_bench_load_f2",  3000, 64, SCHED_FIFO,  25, 1, 1 },
        { "ipc_unix_64b",         "ipc:///tmp/nng_rt_bench.ipc",3000, 64, SCHED_FIFO,  20, 0, 1 },
        { "tcp_loopback_64b",     "tcp://127.0.0.1:19455",      3000, 64, SCHED_FIFO,  20, 0, 1 },
    };
    const int n_suite = (int) (sizeof(suite) / sizeof(suite[0]));
    bench_stats results[6];

    printf("QNX Real-Time NNG Benchmark (ClockCycles cps=%" PRIu64 " Hz)\n", cps);
    printf("Target: %s %s %s (%s) | NNG %s\n",
        uts.sysname, uts.release, uts.version, uts.machine, nng_ver);
    printf("-------------------------------------------------------------------------------------------------\n");
    printf("%-22s %7s %9s %9s %9s %9s %9s %9s %10s\n",
        "Scenario", "Iters", "Min(us)", "p50(us)", "p95(us)", "p99(us)", "p99.9(us)", "Max(us)", "Msg/s");
    printf("-------------------------------------------------------------------------------------------------\n");

    for (int i = 0; i < n_suite; i++) {
        if (run_bench(&suite[i], cps, &results[i]) != 0) {
            fprintf(stderr, "Benchmark %s failed!\n", suite[i].name);
            return 1;
        }
        printf("%-22s %7d %9.2f %9.2f %9.2f %9.2f %9.2f %9.2f %10.0f\n",
            suite[i].name, suite[i].iters,
            results[i].min_us, results[i].p50_us, results[i].p95_us,
            results[i].p99_us, results[i].p999_us, results[i].max_us,
            results[i].msg_per_sec);
    }

    if (json_path != NULL) {
        FILE *jf = fopen(json_path, "w");
        if (jf != NULL) {
            fprintf(jf, "{\n");
            fprintf(jf, "  \"target\": \"%s %s %s (%s)\",\n",
                uts.sysname, uts.release, uts.version, uts.machine);
            fprintf(jf, "  \"nng_version\": \"%s\",\n", nng_ver);
            fprintf(jf, "  \"cycles_per_sec\": %" PRIu64 ",\n", cps);
            fprintf(jf, "  \"scenarios\": [\n");
            for (int i = 0; i < n_suite; i++) {
                fprintf(jf,
                    "    {\"name\": \"%s\", \"url\": \"%s\", \"iters\": %d, \"msg_size\": %zu, "
                    "\"cpu_hog\": %s, \"prio\": %d, \"init_at_prio\": %s, \"min_us\": %.3f, \"p50_us\": %.3f, "
                    "\"p95_us\": %.3f, \"p99_us\": %.3f, \"p999_us\": %.3f, \"max_us\": %.3f, "
                    "\"mean_us\": %.3f, \"msg_per_sec\": %.1f}%s\n",
                    suite[i].name, suite[i].url, suite[i].iters, suite[i].msg_size,
                    suite[i].cpu_hog ? "true" : "false", suite[i].prio,
                    suite[i].init_at_prio ? "true" : "false",
                    results[i].min_us, results[i].p50_us, results[i].p95_us,
                    results[i].p99_us, results[i].p999_us, results[i].max_us,
                    results[i].mean_us, results[i].msg_per_sec,
                    (i + 1 < n_suite) ? "," : "");
            }
            fprintf(jf, "  ]\n}\n");
            fclose(jf);
        }
    }

    return 0;
}
