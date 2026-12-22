/* find_game.h - the running game's process, and the rights a payload needs to touch it. Shared by the payload
 * (one/ps5fg.c), the launch injector (m2inj.c), the module loader (m3b3/m3b3c.c), the auto-launcher
 * (auto/ps5fg_auto.c) and fwprobe.c, so that all of them know the same title IDs (gta_titles.h). */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "gta_titles.h"

#define AUTHID_DEBUGGER UINT64_C(0x4800000000010003)

typedef struct app_info {
    uint32_t app_id;
    uint64_t unknown1;
    uint32_t app_type;
    char title_id[10];
    char unknown2[0x3c];
} app_info_t;
int sceKernelGetAppInfo(pid_t pid, app_info_t *info);

/* our own credentials only; the game's are not touched */
static inline void raise_rights(void) {
    static const uint8_t caps[16] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                     0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const pid_t self = getpid();
    if (kernel_get_ucred_authid(self) != AUTHID_DEBUGGER) {
        (void)kernel_set_ucred_authid(self, AUTHID_DEBUGGER);
        (void)kernel_set_ucred_caps(self, caps);
    }
}

/* the game's eboot process under any GTA VI title ID, 0 = not running, -1 = the process list cannot be read. *title
 * (may be NULL): the ID it runs under. The name is checked first: m2inj asks every 15 ms, and the app info is a call
 * into the system per process. */
static inline pid_t find_game_title(const char **title) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0)
        return -1;
    len += len / 4;
    uint8_t *buf = malloc(len);
    if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0) {
        free(buf);
        return -1;
    }
    pid_t found = 0;
    for (uint8_t *p = buf; p + sizeof(int) <= buf + len;) {
        const struct kinfo_proc *ki = (const struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0)
            break;
        app_info_t ai;
        memset(&ai, 0, sizeof(ai));
        if (strstr(ki->ki_comm, "eboot") != NULL && sceKernelGetAppInfo(ki->ki_pid, &ai) == 0) {
            const char *t = gta_title_in(&ai, sizeof(ai));
            if (t) {
                found = ki->ki_pid;
                if (title)
                    *title = t;
            }
        }
        p += ki->ki_structsize;
    }
    free(buf);
    return found;
}
static inline pid_t find_game(void) { return find_game_title(NULL); }
