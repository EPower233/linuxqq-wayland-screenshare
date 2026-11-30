/*
 * qq_share_hook.c — Seamless On-Demand Wayland Screen-Share Hook for Linux QQ NT (3.2+)
 * SPDX-License-Identifier: MIT
 *
 * Architecture & Version-Independent Design (works on both x86_64 and aarch64!):
 *   1. Unlocks Wayland Gate in `libAVSDKPlugin.so`:
 *      Intercepts `getenv("XDG_SESSION_TYPE")` when called from `libAVSDKPlugin.so` (via `dladdr`),
 *      returning `"x11"` so `IsScreenShareEnvAvailable()` and `OnCheckScreenShareAvailableRsp()`
 *      succeed instead of aborting with "Screen share on wayland is not yet supported!".
 *
 *   2. Zero-False-Positive On-Demand Bridge Wakeup:
 *      In QQ's Electron Browser main process (excluding `--type=*` child processes),
 *      `WindowCapturerX11` is the ONLY caller of `XCompositeQueryExtension` inside the `/qq`
 *      binary itself (whereas `libgdk-3.so.0` calls `XCompositeQueryExtension` at QQ login).
 *      Verifying via `dladdr(__builtin_return_address(0))` that the caller ends with `"/qq"`
 *      wakes `qq-share-bridge` strictly BEFORE `GetSourceList()` enumerates windows on the very
 *      first click — with ZERO startup/login popups and ZERO hardcoded binary offsets!
 *
 *   3. Capture Heartbeat & External Child Cleanup:
 *      Updates `/run/user/$UID/qq-share-bridge.active` once/sec when `broadcast-core.so` calls
 *      `XShmGetImage` / `XGetImage`, and strips `LD_PRELOAD` for non-QQ child processes (e.g.
 *      when opening external links in the user's browser).
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef HOOK_SO_PATH
#define HOOK_SO_PATH "/usr/local/lib64/libqq_share_hook.so"
#endif

#ifndef BRIDGE_BIN
#define BRIDGE_BIN "/usr/local/bin/qq-share-bridge"
#endif

typedef void *(*dlsym_fn_t)(void *, const char *);
typedef char *(*getenv_fn_t)(const char *);
typedef void *(*xgetimage_fn_t)(void *, unsigned long, int, int, unsigned int, unsigned int, unsigned long, int);
typedef int (*xshmgetimage_fn_t)(void *, unsigned long, void *, int, int, unsigned long);
typedef int (*xcomp_query_ext_fn_t)(void *, int *, int *);
typedef void (*xcomp_redir_fn_t)(void *, unsigned long, int);

static dlsym_fn_t real_dlsym_fn = NULL;
static getenv_fn_t real_getenv_fn = NULL;
static xgetimage_fn_t real_XGetImage_fn = NULL;
static xshmgetimage_fn_t real_XShmGetImage_fn = NULL;
static xcomp_query_ext_fn_t real_XCompositeQueryExtension_fn = NULL;
static xcomp_redir_fn_t real_XCompositeRedirectWindow_fn = NULL;

static int is_qq_browser = 0;
static int is_qq_any = 0;
static volatile time_t last_beat_sec = 0;

static int str_ends_with(const char *s, const char *suffix) {
    if (!s || !suffix) return 0;
    size_t ls = strlen(s), lf = strlen(suffix);
    return ls >= lf && strcmp(s + ls - lf, suffix) == 0;
}

static void init_real_dlsym(void) {
    if (real_dlsym_fn) return;
    real_dlsym_fn = (dlsym_fn_t)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.34");
    if (!real_dlsym_fn)
        real_dlsym_fn = (dlsym_fn_t)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5");
    if (!real_dlsym_fn)
        real_dlsym_fn = (dlsym_fn_t)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.17");
}

static void get_runtime_file(char *buf, size_t sz, const char *suffix) {
    const char *rdir = real_getenv_fn ? real_getenv_fn("XDG_RUNTIME_DIR") : NULL;
    if (rdir && rdir[0])
        snprintf(buf, sz, "%s/qq-share-bridge.%s", rdir, suffix);
    else
        snprintf(buf, sz, "/run/user/%u/qq-share-bridge.%s", (unsigned)getuid(), suffix);
}

static void touch_heartbeat(void) {
    time_t now = time(NULL);
    if (now == last_beat_sec) return;
    last_beat_sec = now;
    char path[256];
    get_runtime_file(path, sizeof(path), "active");
    int fd = open(path, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (fd >= 0) {
        utimensat(AT_FDCWD, path, NULL, 0);
        close(fd);
    }
}

static int get_bridge_state(void) {
    char xid_path[256], state_path[256];
    get_runtime_file(xid_path, sizeof(xid_path), "xid");
    get_runtime_file(state_path, sizeof(state_path), "state");

    FILE *f = fopen(xid_path, "re");
    if (!f) return 0;
    int pid = 0;
    int alive = (fscanf(f, "%d", &pid) == 1 && pid > 1 && kill((pid_t)pid, 0) == 0);
    fclose(f);
    if (!alive) return 0;

    FILE *sf = fopen(state_path, "re");
    if (!sf) return 1;
    char st[32] = {0};
    if (fgets(st, sizeof(st), sf) != NULL) {
        if (strncmp(st, "streaming", 9) == 0) {
            fclose(sf);
            return 2;
        }
        if (strncmp(st, "cancelled", 9) == 0) {
            fclose(sf);
            return -1;
        }
    }
    fclose(sf);
    return 1;
}

static void ensure_bridge_started_and_ready(void) {
    int st = get_bridge_state();
    if (st == 2) return;

    if (st <= 0) {
        char xid_path[256], state_path[256];
        get_runtime_file(xid_path, sizeof(xid_path), "xid");
        get_runtime_file(state_path, sizeof(state_path), "state");
        unlink(xid_path);
        unlink(state_path);

        const char *orig_wl = real_getenv_fn ? real_getenv_fn("ORIG_WAYLAND_DISPLAY") : NULL;
        const char *orig_st = real_getenv_fn ? real_getenv_fn("ORIG_XDG_SESSION_TYPE") : NULL;
        const char *orig_dt = real_getenv_fn ? real_getenv_fn("ORIG_XDG_CURRENT_DESKTOP") : NULL;

        pid_t pid = fork();
        if (pid == 0) {
            pid_t pid2 = fork();
            if (pid2 == 0) {
                setsid();
                unsetenv("LD_PRELOAD");
                setenv("XDG_SESSION_TYPE", (orig_st && orig_st[0]) ? orig_st : "wayland", 1);
                if (orig_dt && orig_dt[0])
                    setenv("XDG_CURRENT_DESKTOP", orig_dt, 1);
                if (orig_wl && orig_wl[0])
                    setenv("WAYLAND_DISPLAY", orig_wl, 1);
                else
                    setenv("WAYLAND_DISPLAY", "wayland-0", 0);

                int devnull = open("/dev/null", O_RDWR);
                if (devnull >= 0) {
                    dup2(devnull, STDIN_FILENO);
                    dup2(devnull, STDOUT_FILENO);
                    dup2(devnull, STDERR_FILENO);
                    if (devnull > 2) close(devnull);
                }
                long maxfd = sysconf(_SC_OPEN_MAX);
                if (maxfd < 0 || maxfd > 4096) maxfd = 1024;
                for (int fd = 3; fd < (int)maxfd; fd++) close(fd);
                execl(BRIDGE_BIN, BRIDGE_BIN, "--auto", (char *)NULL);
                _exit(127);
            }
            _exit(0);
        } else if (pid > 0) {
            waitpid(pid, NULL, 0);
        }
    }

    for (int i = 0; i < 600; i++) {
        int cur = get_bridge_state();
        if (cur == 2 || cur == -1) break;
        if (i > 25 && cur == 0) break;
        usleep(50000);
    }
}

__attribute__((constructor))
static void hook_init(void) {
    init_real_dlsym();
    if (real_dlsym_fn)
        real_getenv_fn = (getenv_fn_t)real_dlsym_fn(RTLD_NEXT, "getenv");

    char exe[512] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) exe[n] = '\0';

    if (str_ends_with(exe, "/qq")) {
        is_qq_any = 1;
        char cmdline[4096] = {0};
        int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            ssize_t cn = read(fd, cmdline, sizeof(cmdline) - 1);
            close(fd);
            int has_type = 0;
            for (ssize_t i = 0; i + 7 < cn; i++) {
                if (memcmp(cmdline + i, "--type=", 7) == 0) {
                    has_type = 1;
                    break;
                }
            }
            if (!has_type)
                is_qq_browser = 1;
        }
    } else {
        /* External child process (e.g. browser opened from QQ chat): restore native Wayland env */
        const char *p = real_getenv_fn ? real_getenv_fn("LD_PRELOAD") : NULL;
        if (p && strcmp(p, HOOK_SO_PATH) == 0)
            unsetenv("LD_PRELOAD");
        const char *orig_wl = real_getenv_fn ? real_getenv_fn("ORIG_WAYLAND_DISPLAY") : NULL;
        const char *orig_st = real_getenv_fn ? real_getenv_fn("ORIG_XDG_SESSION_TYPE") : NULL;
        if (orig_wl && orig_wl[0])
            setenv("WAYLAND_DISPLAY", orig_wl, 1);
        if (orig_st && orig_st[0])
            setenv("XDG_SESSION_TYPE", orig_st, 1);
    }
}

char *getenv(const char *name) {
    if (!real_getenv_fn) {
        init_real_dlsym();
        if (real_dlsym_fn)
            real_getenv_fn = (getenv_fn_t)real_dlsym_fn(RTLD_NEXT, "getenv");
    }
    if (is_qq_any && name && name[0] == 'X' && strcmp(name, "XDG_SESSION_TYPE") == 0) {
        void *ret = __builtin_return_address(0);
        Dl_info info;
        if (ret && dladdr(ret, &info) && info.dli_fname &&
            strstr(info.dli_fname, "libAVSDKPlugin.so") != NULL) {
            return (char *)"x11";
        }
    }
    return real_getenv_fn ? real_getenv_fn(name) : NULL;
}

void *XGetImage(void *dpy, unsigned long d, int x, int y,
                unsigned int w, unsigned int h, unsigned long plane_mask, int format) {
    if (!real_XGetImage_fn) {
        init_real_dlsym();
        real_XGetImage_fn = (xgetimage_fn_t)real_dlsym_fn(RTLD_NEXT, "XGetImage");
        if (!real_XGetImage_fn) {
            void *lx = dlopen("libX11.so.6", RTLD_LAZY | RTLD_NOLOAD);
            if (lx) real_XGetImage_fn = (xgetimage_fn_t)real_dlsym_fn(lx, "XGetImage");
        }
    }
    if (w >= 160 && h >= 120)
        touch_heartbeat();
    return real_XGetImage_fn ? real_XGetImage_fn(dpy, d, x, y, w, h, plane_mask, format) : NULL;
}

int XShmGetImage(void *dpy, unsigned long d, void *image, int x, int y, unsigned long plane_mask) {
    if (!real_XShmGetImage_fn) {
        init_real_dlsym();
        real_XShmGetImage_fn = (xshmgetimage_fn_t)real_dlsym_fn(RTLD_NEXT, "XShmGetImage");
        if (!real_XShmGetImage_fn) {
            void *lxe = dlopen("libXext.so.6", RTLD_LAZY | RTLD_NOLOAD);
            if (lxe) real_XShmGetImage_fn = (xshmgetimage_fn_t)real_dlsym_fn(lxe, "XShmGetImage");
        }
    }
    touch_heartbeat();
    return real_XShmGetImage_fn ? real_XShmGetImage_fn(dpy, d, image, x, y, plane_mask) : 0;
}

int XCompositeQueryExtension(void *dpy, int *event_base_p, int *error_base_p) {
    if (!real_XCompositeQueryExtension_fn) {
        init_real_dlsym();
        real_XCompositeQueryExtension_fn = (xcomp_query_ext_fn_t)real_dlsym_fn(RTLD_NEXT, "XCompositeQueryExtension");
        if (!real_XCompositeQueryExtension_fn) {
            void *lxc = dlopen("libXcomposite.so.1", RTLD_LAZY | RTLD_NOLOAD);
            if (lxc) real_XCompositeQueryExtension_fn = (xcomp_query_ext_fn_t)real_dlsym_fn(lxc, "XCompositeQueryExtension");
        }
    }
    if (is_qq_browser) {
        void *ret = __builtin_return_address(0);
        Dl_info info;
        if (ret && dladdr(ret, &info) && info.dli_fname && str_ends_with(info.dli_fname, "/qq"))
            ensure_bridge_started_and_ready();
    }
    return real_XCompositeQueryExtension_fn ? real_XCompositeQueryExtension_fn(dpy, event_base_p, error_base_p) : 0;
}

void XCompositeRedirectWindow(void *dpy, unsigned long window, int update) {
    if (!real_XCompositeRedirectWindow_fn) {
        init_real_dlsym();
        real_XCompositeRedirectWindow_fn = (xcomp_redir_fn_t)real_dlsym_fn(RTLD_NEXT, "XCompositeRedirectWindow");
        if (!real_XCompositeRedirectWindow_fn) {
            void *lxc = dlopen("libXcomposite.so.1", RTLD_LAZY | RTLD_NOLOAD);
            if (lxc) real_XCompositeRedirectWindow_fn = (xcomp_redir_fn_t)real_dlsym_fn(lxc, "XCompositeRedirectWindow");
        }
    }
    if (is_qq_browser) {
        void *ret = __builtin_return_address(0);
        Dl_info info;
        if (ret && dladdr(ret, &info) && info.dli_fname && str_ends_with(info.dli_fname, "/qq"))
            ensure_bridge_started_and_ready();
    }
    if (real_XCompositeRedirectWindow_fn)
        real_XCompositeRedirectWindow_fn(dpy, window, update);
}

void *dlsym(void *handle, const char *symbol) {
    init_real_dlsym();
    if (symbol) {
        if (strcmp(symbol, "XGetImage") == 0) {
            void *orig = real_dlsym_fn(handle, symbol);
            if (orig && !real_XGetImage_fn) real_XGetImage_fn = (xgetimage_fn_t)orig;
            return orig ? (void *)&XGetImage : NULL;
        }
        if (strcmp(symbol, "XShmGetImage") == 0) {
            void *orig = real_dlsym_fn(handle, symbol);
            if (orig && !real_XShmGetImage_fn) real_XShmGetImage_fn = (xshmgetimage_fn_t)orig;
            return orig ? (void *)&XShmGetImage : NULL;
        }
    }
    return real_dlsym_fn(handle, symbol);
}
