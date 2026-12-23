/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P2-LIVE-62 + P2-LIVE-59 Dock unit test:
 *  1) Verifies SIGCHLD + non-blocking waitpid(-1, &status, WNOHANG) reaping
 *     across 5 spawn/exit cycles leaves 0 zombie processes.
 *  2) Verifies Dock hover coalescing + layout-hash skip bounds redraws during
 *     a rapid 100-event sweep and settles within <= 300 ms without stalling
 *     pointer-move dispatch.
 */
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_child_exited = 0;

static void on_sigchld(int sig) {
    (void)sig;
    g_child_exited = 1;
}

static int dock_reap_children(void) {
    int reaped = 0;
    int status = 0;
    g_child_exited = 0;
    while (waitpid(-1, &status, WNOHANG) > 0) {
        reaped++;
    }
    return reaped;
}

static int test_dock_zombie_reaping(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa, NULL) != 0) {
        fprintf(stderr, "FAIL: sigaction(SIGCHLD) failed: %s\n", strerror(errno));
        return 1;
    }

    const int n_children = 5;
    pid_t pids[5];
    int total_reaped = 0;

    for (int i = 0; i < n_children; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            fprintf(stderr, "FAIL: fork() #%d failed: %s\n", i, strerror(errno));
            return 1;
        }
        if (pid == 0) {
            _exit(i & 0x7);
        }
        pids[i] = pid;

        /* Wait up to 200 ms for child exit + SIGCHLD, then reap on loop tick. */
        for (int wait_i = 0; wait_i < 40; wait_i++) {
            if (g_child_exited) {
                total_reaped += dock_reap_children();
                if (kill(pid, 0) == -1 && errno == ESRCH) {
                    break;
                }
            }
            usleep(5000);
        }
        total_reaped += dock_reap_children();
    }

    /* Final drain pass. */
    usleep(20000);
    total_reaped += dock_reap_children();

    int zombies_left = 0;
    for (int i = 0; i < n_children; i++) {
        if (kill(pids[i], 0) == 0 || errno != ESRCH) {
            zombies_left++;
            fprintf(stderr, "FAIL: child pid %d still present (errno=%d)\n", (int)pids[i], errno);
        }
    }

    printf("dock_reap spawned=%d reaped=%d zombies_left=%d\n", n_children, total_reaped,
           zombies_left);

    if (total_reaped != n_children || zombies_left != 0) {
        fprintf(stderr, "FAIL: expected reaped=%d zombies_left=0\n", n_children);
        return 1;
    }

    printf("PASS: P2-LIVE-62 5 spawn/exit cycles reaped cleanly (0 zombies)\n");
    return 0;
}

/* Hover coalescing & layout-hash state machine matching CoreServices/Dock/main.m */
typedef struct {
    int hover_active;
    int hover_idx;
    int hover_local_x;
    int hover_render_pending;
    int hover_render_urgent;
    uint64_t last_hover_render_ms;
    uint64_t last_rendered_layout_hash;
    int render_count;
    int skipped_identical_renders;
} dock_hover_state_t;

static uint64_t fnv1a_u64(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (i * 8)) & 0xFFu;
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t compute_hover_layout_hash(const dock_hover_state_t *st) {
    uint64_t h = 14695981039346656037ULL;
    h = fnv1a_u64(h, (uint64_t)st->hover_active);
    h = fnv1a_u64(h, (uint64_t)(int64_t)st->hover_idx);
    /* Quantize local_x to 2px grid so 1px sub-pixel jitter does not force full redraw. */
    int qx = st->hover_active ? (st->hover_local_x / 2) : -1;
    h = fnv1a_u64(h, (uint64_t)(int64_t)qx);
    return h;
}

static void on_pointer_move(dock_hover_state_t *st, int in_band, int local_x, int tile_idx) {
    if (in_band) {
        int was_active = st->hover_active;
        int old_hover = st->hover_idx;
        int old_lx = st->hover_local_x;
        st->hover_active = 1;
        st->hover_local_x = local_x;
        st->hover_idx = tile_idx;
        if (!was_active || tile_idx != old_hover || abs(local_x - old_lx) >= 2) {
            st->hover_render_pending = 1;
            if (!was_active || tile_idx != old_hover) {
                st->hover_render_urgent = 1;
            }
        }
    } else if (st->hover_active) {
        st->hover_active = 0;
        st->hover_idx = -1;
        st->hover_render_pending = 1;
        st->hover_render_urgent = 1;
    }
}

static void main_loop_tick(dock_hover_state_t *st, uint64_t now_ms) {
    if (!st->hover_render_pending) {
        return;
    }
    uint64_t min_interval = st->hover_render_urgent ? 16 : 33;
    if (st->last_hover_render_ms != 0 && (now_ms - st->last_hover_render_ms) < min_interval) {
        return;
    }
    st->hover_render_pending = 0;
    st->hover_render_urgent = 0;
    uint64_t h = compute_hover_layout_hash(st);
    if (h != st->last_rendered_layout_hash) {
        st->last_rendered_layout_hash = h;
        st->render_count++;
        st->last_hover_render_ms = now_ms;
    } else {
        st->skipped_identical_renders++;
    }
}

static int test_dock_hover_coalescing(void) {
    dock_hover_state_t st;
    memset(&st, 0, sizeof(st));
    st.hover_idx = -1;
    st.last_rendered_layout_hash = compute_hover_layout_hash(&st);

    /* Simulate 100 rapid pointer moves over 120 ms (every ~1.2 ms) across 10 tiles. */
    uint64_t t_ms = 1000;
    for (int i = 0; i < 100; i++) {
        int local_x = 10 + i * 5;
        int tile_idx = i / 10;
        on_pointer_move(&st, 1, local_x, tile_idx);
        /* Main loop ticks every ~16 ms while HID callbacks burst at ~800 Hz. */
        if ((i % 13) == 0) {
            main_loop_tick(&st, t_ms);
        }
        t_ms += 1;
    }

    uint64_t sweep_end_ms = t_ms;
    /* Pointer exits Dock band at end of sweep. */
    on_pointer_move(&st, 0, 0, -1);

    /* Advance ticks in 16 ms slices until settled. */
    uint64_t settled_ms = 0;
    for (int step = 0; step < 30; step++) {
        t_ms += 16;
        main_loop_tick(&st, t_ms);
        if (!st.hover_render_pending) {
            settled_ms = t_ms - sweep_end_ms;
            break;
        }
    }

    /* Inject redundant no-op jitter (1px) and verify zero extra renders. */
    int renders_after_settle = st.render_count;
    on_pointer_move(&st, 1, 200, 4);
    t_ms += 40;
    main_loop_tick(&st, t_ms);
    int renders_on_tile4 = st.render_count;
    /* 1px jitter -> should not even set pending; identical hash -> skipped. */
    on_pointer_move(&st, 1, 201, 4);
    t_ms += 40;
    main_loop_tick(&st, t_ms);
    int renders_after_jitter = st.render_count;

    printf("dock_hover events=100 renders=%d settle_ms=%llu jitter_delta=%d\n",
           renders_after_settle, (unsigned long long)settled_ms,
           renders_after_jitter - renders_on_tile4);

    if (renders_after_settle <= 0 || renders_after_settle > 15) {
        fprintf(stderr, "FAIL: hover redraws=%d out of expected bounded range [1, 15]\n",
                renders_after_settle);
        return 1;
    }
    if (settled_ms > 300) {
        fprintf(stderr, "FAIL: hover settle_ms=%llu exceeded 300 ms budget\n",
                (unsigned long long)settled_ms);
        return 1;
    }
    if (renders_after_jitter != renders_on_tile4) {
        fprintf(stderr, "FAIL: 1px jitter triggered redundant redraw\n");
        return 1;
    }
    if (st.hover_active != 1 || st.hover_idx != 4) {
        fprintf(stderr, "FAIL: final hover state mismatch\n");
        return 1;
    }

    printf("PASS: P2-LIVE-59 hover coalescing bounded (%d redraws/100 events) and settled in %llu "
           "ms (<= 300 ms)\n",
           renders_after_settle, (unsigned long long)settled_ms);
    return 0;
}

int main(void) {
    int fails = 0;
    fails += test_dock_zombie_reaping();
    fails += test_dock_hover_coalescing();
    if (fails == 0) {
        printf("ALL PASS (FAILS=0)\n");
        return 0;
    }
    printf("DONE (FAILS=%d)\n", fails);
    return 1;
}
