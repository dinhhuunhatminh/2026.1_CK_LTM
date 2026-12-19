/*
 * loadtest.c - kiểm thử chịu tải nhiều client đồng thời tới thiết bị device_sim.
 *
 * Chạy mặc định qua `make loadtest` (tự khởi tạo thiết bị PUMP nội bộ trên 127.0.0.1)
 * hoặc trỏ tới một device_sim đang chạy qua `--host <ip> --port <cổng>`.
 *
 * Tham số tùy chọn:
 *   --clients <N>     chạy một mức N client (mặc định 16, 64, 100 với server nội bộ)
 *   --cmds <M>        số lệnh mỗi client gửi sau CONNECT (mặc định 50)
 *   --host <ip>       địa chỉ thiết bị ngoài (nếu bỏ qua sẽ tự mở server nội bộ)
 *   --port <cổng>     cổng TCP thiết bị ngoài
 *   --password <mk>   mật khẩu kết nối (mặc định "1234")
 *   --timeout <ms>    timeout mỗi thao tác mạng (mặc định 3000 ms)
 *   --help            in hướng dẫn
 */
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "client.h"
#include "device.h"
#include "linebuf.h"
#include "netutil.h"
#include "proto.h"
#include "server.h"
#include "simclock.h"
#include "util.h"

#define DEFAULT_CMDS       50
#define DEFAULT_TIMEOUT_MS 3000

typedef struct {
    const char *host;
    int         port;
    const char *password;
    int         num_cmds;
    int         timeout_ms;
    int         distinct_apps; /* 1: mỗi client 1 app_id riêng; 0: xoay vòng 16 app_id */
} load_cfg_t;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t  condition;
    int             remaining;
} connection_gate_t;

typedef struct {
    int        worker_id;
    load_cfg_t cfg;
    connection_gate_t *gate;
    int        connect_ok;
    int        connect_205;
    int        connect_other_err;
    int        cmds_ok;
    int        cmds_err;
    double    *latencies_ms;
    int        lat_count;
    int        lat_cap;
} worker_res_t;

typedef struct {
    device_t     dev;
    server_t     srv;
    char         root[128];
    atomic_int   running;
    pthread_t    th;
} local_dev_t;

/* Preserve the burst: successful sockets stay open until every client has
 * tried CONNECT. A thread that could not start still counts as arrived. */
static void connection_arrived(connection_gate_t *gate, int wait) {
    pthread_mutex_lock(&gate->mutex);
    if (--gate->remaining == 0) pthread_cond_broadcast(&gate->condition);
    while (wait && gate->remaining > 0)
        pthread_cond_wait(&gate->condition, &gate->mutex);
    pthread_mutex_unlock(&gate->mutex);
}

static void *local_server_loop(void *arg) {
    local_dev_t *ld = (local_dev_t *)arg;
    while (atomic_load(&ld->running)) {
        server_step(&ld->srv, 5);
    }
    return NULL;
}

static void remove_local_data(const local_dev_t *ld) {
    char path[200];
    snprintf(path, sizeof path, "%s/state/P01.state", ld->root);
    unlink(path);
    snprintf(path, sizeof path, "%s/log/P01.log", ld->root);
    unlink(path);
    snprintf(path, sizeof path, "%s/state", ld->root);
    rmdir(path);
    snprintf(path, sizeof path, "%s/log", ld->root);
    rmdir(path);
    rmdir(ld->root);
}

static int start_local_device(local_dev_t *ld, const char *password) {
    device_config_t cfg;

    memset(ld, 0, sizeof *ld);
    atomic_init(&ld->running, 0);
    snprintf(ld->root, sizeof ld->root, "/tmp/loadtest_XXXXXX");
    if (mkdtemp(ld->root) == NULL) {
        ld->root[0] = '\0';
        return -1;
    }
    memset(&cfg, 0, sizeof cfg);
    cfg.type = DEV_PUMP;
    snprintf(cfg.id, sizeof cfg.id, "P01");
    snprintf(cfg.password, sizeof cfg.password, "%s", password);
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", ld->root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", ld->root);
    cfg.timescale = 1.0;

    if (device_init(&ld->dev, &cfg, simclock_real_ms(), NULL, 0) != 0 ||
        server_open(&ld->srv, &ld->dev, "127.0.0.1", 0, -1) != 0) {
        remove_local_data(ld);
        return -1;
    }
    atomic_store(&ld->running, 1);
    if (pthread_create(&ld->th, NULL, local_server_loop, ld) != 0) {
        atomic_store(&ld->running, 0);
        server_close(&ld->srv);
        remove_local_data(ld);
        return -1;
    }
    return 0;
}

static void stop_local_device(local_dev_t *ld) {
    atomic_store(&ld->running, 0);
    pthread_join(ld->th, NULL);
    server_close(&ld->srv);
    remove_local_data(ld);
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    if (da < db) return -1;
    if (da > db) return 1;
    return 0;
}

static void record_lat(worker_res_t *w, double ms) {
    if (w->lat_count < w->lat_cap) {
        w->latencies_ms[w->lat_count++] = ms;
    }
}

static void *worker_run(void *arg) {
    worker_res_t *w = (worker_res_t *)arg;
    dev_conn_t conn;
    dev_reply_t rep;
    char app_id[32];
    int64_t t0, t1;
    int rc;

    if (w->cfg.distinct_apps) {
        snprintf(app_id, sizeof app_id, "app_%04d", w->worker_id);
    } else {
        snprintf(app_id, sizeof app_id, "app_%02d", w->worker_id % 16);
    }

    t0 = simclock_real_ms();
    rc = dev_connect(&conn, w->cfg.host, w->cfg.port, app_id,
                     w->cfg.password, w->cfg.timeout_ms, &rep);
    t1 = simclock_real_ms();
    connection_arrived(w->gate, rc == PROTO_OK);

    if (rc == PROTO_OK) {
        w->connect_ok = 1;
        record_lat(w, (double)(t1 - t0));
    } else if (rc == PROTO_TOO_MANY_APPS) {
        w->connect_205 = 1;
        return NULL;
    } else {
        w->connect_other_err = 1;
        return NULL;
    }

    for (int i = 0; i < w->cfg.num_cmds; i++) {
        const char *cmd;
        int mod = i % 3;
        if (mod == 0) {
            cmd = "STATUS";
        } else if (mod == 1) {
            cmd = "PARAMS";
        } else {
            cmd = "SET HMIN 30";
        }
        t0 = simclock_real_ms();
        rc = dev_send_cmd(&conn, cmd, &rep);
        t1 = simclock_real_ms();
        if (rc == PROTO_OK) {
            w->cmds_ok++;
            record_lat(w, (double)(t1 - t0));
        } else {
            w->cmds_err++;
            if (rc < 0) {
                break; /* mất kết nối hoặc timeout */
            }
        }
    }

    dev_close(&conn);
    return NULL;
}

static int run_burst_level(const load_cfg_t *cfg, int nclients, const char *label) {
    pthread_t *threads = calloc((size_t)nclients, sizeof *threads);
    worker_res_t *workers = calloc((size_t)nclients, sizeof *workers);
    double *all_lat = NULL;
    int lat_per_worker = cfg->num_cmds + 1;
    int total_lat = 0;
    int64_t t_start, t_end;
    int conn_ok = 0, conn_205 = 0, conn_err = 0;
    int cmds_ok = 0, cmds_err = 0;
    int start_errors = 0;
    double elapsed_sec, throughput, sum_lat = 0.0, avg_lat = 0.0, p95_lat = 0.0, max_lat = 0.0;

    if (!threads || !workers) {
        free(threads);
        free(workers);
        fprintf(stderr, "Không đủ bộ nhớ cấp phát cho %d client.\n", nclients);
        return -1;
    }

    connection_gate_t gate = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, nclients};
    for (int i = 0; i < nclients; i++) {
        workers[i].worker_id = i;
        workers[i].cfg = *cfg;
        workers[i].gate = &gate;
        workers[i].lat_cap = lat_per_worker;
        workers[i].latencies_ms = calloc((size_t)lat_per_worker, sizeof(double));
    }

    t_start = simclock_real_ms();
    for (int i = 0; i < nclients; i++) {
        if (!workers[i].latencies_ms || pthread_create(&threads[i], NULL, worker_run, &workers[i]) != 0) {
            start_errors++;
            threads[i] = 0;
            connection_arrived(&gate, 0);
        }
    }
    for (int i = 0; i < nclients; i++) {
        if (threads[i]) {
            pthread_join(threads[i], NULL);
        }
    }
    t_end = simclock_real_ms();
    pthread_cond_destroy(&gate.condition);
    pthread_mutex_destroy(&gate.mutex);

    all_lat = malloc((size_t)nclients * (size_t)lat_per_worker * sizeof(double));
    for (int i = 0; i < nclients; i++) {
        conn_ok  += workers[i].connect_ok;
        conn_205 += workers[i].connect_205;
        conn_err += workers[i].connect_other_err;
        cmds_ok  += workers[i].cmds_ok;
        cmds_err += workers[i].cmds_err;
        if (all_lat) {
            for (int j = 0; j < workers[i].lat_count; j++) {
                double v = workers[i].latencies_ms[j];
                all_lat[total_lat++] = v;
                sum_lat += v;
                if (v > max_lat) max_lat = v;
            }
        }
        free(workers[i].latencies_ms);
    }

    elapsed_sec = (double)(t_end - t_start) / 1000.0;
    if (elapsed_sec <= 0.0) elapsed_sec = 0.001;
    throughput = (double)(conn_ok + cmds_ok) / elapsed_sec;
    if (total_lat > 0 && all_lat) {
        qsort(all_lat, (size_t)total_lat, sizeof(double), cmp_double);
        avg_lat = sum_lat / (double)total_lat;
        p95_lat = all_lat[(size_t)((double)(total_lat - 1) * 0.95)];
    }

    printf("\n[%s] %d client x %d lệnh (%s):\n",
           label, nclients, cfg->num_cmds,
           cfg->distinct_apps ? "app_id riêng" : "xoay vòng 16 app_id");
    printf("  - Kết nối: thành công=%d | bị từ chối 205 (quá 16 app)=%d | từ chối/lỗi socket=%d\n",
           conn_ok, conn_205, conn_err);
    if (start_errors) fprintf(stderr, "Không tạo được %d client.\n", start_errors);
    printf("  - Lệnh: thành công=%d | thất bại=%d\n", cmds_ok, cmds_err);
    printf("  - Thời gian: %.3f s | Throughput: %.1f req/s\n", elapsed_sec, throughput);
    printf("  - Độ trễ: avg=%.2f ms | p95=%.2f ms | max=%.2f ms\n",
           avg_lat, p95_lat, max_lat);

    free(all_lat);
    free(threads);
    free(workers);
    if (start_errors || cmds_err || cmds_ok != conn_ok * cfg->num_cmds || !conn_ok) return -1;
    if (cfg->distinct_apps)
        return conn_ok == SESSION_MAX_APPS && conn_205 == nclients - conn_ok && !conn_err ? 0 : -1;
    int minimum = nclients < SERVER_MAX_CLIENTS ? nclients : SERVER_MAX_CLIENTS;
    return !conn_205 && conn_ok == minimum && conn_err == nclients - minimum ? 0 : -1;
}

typedef struct {
    int count;
    int ok_count;
} stream_ctx_t;

static void on_stream_line(const char *line, size_t len, int status, void *ctx) {
    stream_ctx_t *sc = (stream_ctx_t *)ctx;
    (void)len;
    sc->count++;
    if (status == LINEBUF_OK && strncmp(line, "100 OK", 6) == 0) {
        sc->ok_count++;
    }
}

/* Kiểm tra stream: (1) gửi từng byte một, (2) gửi nhiều lệnh dính nhau một lúc. */
static int run_stream_stress(const char *host, int port, const char *pw, int timeout_ms) {
    int fd;
    char cmd[256];
    char rbuf[4096];
    linebuf_t lb;
    stream_ctx_t sc;
    dev_conn_t conn;
    dev_reply_t rep;
    int byte_ok = 0, pipeline_ok = 0;

    /* 1. Gửi từng byte một */
    fd = net_tcp_connect(host, port, timeout_ms);
    if (fd >= 0) {
        int n = snprintf(cmd, sizeof cmd, "CONNECT app_00 %s\n", pw);
        for (int i = 0; i < n; i++) {
            if (net_send_all(fd, cmd + i, 1) != 0) break;
        }
        linebuf_init(&lb);
        memset(&sc, 0, sizeof sc);
        while (sc.count < 1) {
            int r = net_recv_timeout(fd, rbuf, sizeof rbuf, timeout_ms);
            if (r <= 0) break;
            linebuf_feed(&lb, rbuf, (size_t)r, on_stream_line, &sc);
        }
        net_close(fd);
        printf("\n[Stream: gửi từng byte một] nhận=%d, hợp lệ=%d\n", sc.count, sc.ok_count);
        byte_ok = sc.count == 1 && sc.ok_count == 1;
    }

    /* 2. Gửi 20 lệnh dính nhau trong một lần gửi */
    if (dev_connect(&conn, host, port, "app_00", pw, timeout_ms, &rep) == PROTO_OK) {
        char burst[2048];
        size_t pos = 0;
        const int want = 20;

        for (int i = 0; i < want; i++) {
            int n = snprintf(burst + pos, sizeof(burst) - pos, "%s %s\n",
                             conn.token, (i % 2 == 0) ? "STATUS" : "PARAMS");
            if (n > 0) pos += (size_t)n;
        }
        (void)net_send_all(conn.fd, burst, pos);
        linebuf_init(&lb);
        memset(&sc, 0, sizeof sc);
        while (sc.count < want) {
            int r = net_recv_timeout(conn.fd, rbuf, sizeof rbuf, timeout_ms);
            if (r <= 0) break;
            linebuf_feed(&lb, rbuf, (size_t)r, on_stream_line, &sc);
        }
        dev_close(&conn);
        printf("[Stream: gửi %d lệnh dính nhau] nhận=%d, hợp lệ=%d\n", want, sc.count, sc.ok_count);
        pipeline_ok = sc.count == want && sc.ok_count == want;
    }
    if (!byte_ok || !pipeline_ok) fprintf(stderr, "Kịch bản stream thất bại.\n");
    return byte_ok && pipeline_ok ? 0 : -1;
}

static int run_scenario(load_cfg_t cfg, int use_local, int clients, const char *label) {
    local_dev_t local_dev;
    if (use_local) {
        if (start_local_device(&local_dev, cfg.password) != 0) {
            fprintf(stderr, "Lỗi: không khởi tạo được thiết bị nội bộ cho loadtest.\n");
            return -1;
        }
        cfg.port = local_dev.srv.tcp_port;
    }
    int result = clients ? run_burst_level(&cfg, clients, label)
                         : run_stream_stress(cfg.host, cfg.port, cfg.password, cfg.timeout_ms);
    if (use_local) stop_local_device(&local_dev);
    return result;
}

int main(int argc, char **argv) {
    load_cfg_t cfg = { "127.0.0.1", 0, "1234", DEFAULT_CMDS, DEFAULT_TIMEOUT_MS, 0 };
    int only_clients = 0;
    int use_local = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Cách dùng: %s [--clients N] [--cmds M] [--host IP --port PORT] [--password MK] [--timeout MS]\n", argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--clients") == 0 && i + 1 < argc) {
            if (util_parse_int(argv[++i], 1, 256, &only_clients) != 0) goto invalid;
        } else if (strcmp(argv[i], "--cmds") == 0 && i + 1 < argc) {
            if (util_parse_int(argv[++i], 1, 1000, &cfg.num_cmds) != 0) goto invalid;
        } else if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
            cfg.host = argv[++i];
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            if (util_parse_int(argv[++i], 1, 65535, &cfg.port) != 0) goto invalid;
            use_local = 0;
        } else if (strcmp(argv[i], "--password") == 0 && i + 1 < argc) {
            cfg.password = argv[++i];
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            if (util_parse_int(argv[++i], 1, 60000, &cfg.timeout_ms) != 0) goto invalid;
        } else goto invalid;
    }

    int failed = 0;
    if (only_clients || !use_local) {
        failed |= run_scenario(cfg, use_local, only_clients ? only_clients : 16, "Tùy chỉnh") != 0;
    } else {
        /* 1. 32 client dùng app_id riêng -> kiểm chứng giới hạn 16 app (16 OK, 16 trả 205) */
        cfg.distinct_apps = 1;
        failed |= run_scenario(cfg, 1, 32, "Kiểm tra giới hạn 16 app") != 0;

        /* 2. Tăng dần tải 16 -> 64 -> 100 client với 16 app hợp lệ -> kiểm chứng giới hạn 64 socket */
        cfg.distinct_apps = 0;
        failed |= run_scenario(cfg, 1, 16, "Mức 1 (trong giới hạn)") != 0;
        failed |= run_scenario(cfg, 1, 64, "Mức 2 (chạm ngưỡng 64 socket)") != 0;
        failed |= run_scenario(cfg, 1, 100, "Mức 3 (vượt ngưỡng 64 socket)") != 0;
    }

    failed |= run_scenario(cfg, use_local, 0, "Stream") != 0;
    printf("\n%s\n", failed ? "LOADTEST THẤT BẠI" : "LOADTEST ĐẠT");
    return failed;

invalid:
    fprintf(stderr, "Tham số không hợp lệ. Dùng --help để xem cách chạy.\n");
    return 2;
}
