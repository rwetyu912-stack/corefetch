/* corefetch - suckless system info fetch
 * MIT/X Consortium License
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

#define VERSION        "1.0.0"
#define LOGO_MAX_LINES 64
#define LOGO_MAX_LEN   256
#define LINE_LEN       512
#define INFO_MAX       16

static const char *default_logo[] = {
    "         /\\",
    "        /  \\",
    "       /    \\",
    "      /  /\\  \\",
    "     /  /  \\  \\",
    "    /  /    \\  \\",
    "   /  /      \\  \\",
    "  /  /        \\  \\",
    " /__/__________\\__\\",
};

/* ---------- helpers ---------- */

static void copy_str(char *dst, size_t dstlen, const char *src) {
    if (dstlen == 0) return;
    size_t n = strnlen(src, dstlen - 1);
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void append_str(char *dst, size_t dstlen, const char *src) {
    size_t cur = strlen(dst);
    if (cur + 1 >= dstlen) return;
    copy_str(dst + cur, dstlen - cur, src);
}

static void rtrim(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' ||
                     s[n-1] == ' '  || s[n-1] == '\t'))
        s[--n] = 0;
}

static int read_file_line(const char *path, char *out, size_t len) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    if (!fgets(out, (int)len, f)) { fclose(f); return 0; }
    fclose(f);
    rtrim(out);
    return 1;
}

static void read_sysfs_hex(const char *path, char *out, size_t len) {
    out[0] = 0;
    char buf[32];
    if (!read_file_line(path, buf, sizeof(buf))) return;
    char *p = buf;
    if (strncmp(p, "0x", 2) == 0) p += 2;
    size_t i = 0;
    while (p[i] && i < len - 1) {
        char c = p[i];
        if (c >= 'A' && c <= 'F') c = (char)(c + 32);
        out[i] = c;
        i++;
    }
    out[i] = 0;
}

/* ---------- distro ---------- */

static void get_distro(char *out, size_t len) {
    FILE *f = fopen("/etc/os-release", "r");
    if (f) {
        char line[LINE_LEN];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
                char *v = line + 12;
                rtrim(v);
                if (*v == '"') v++;
                size_t l = strlen(v);
                if (l > 0 && v[l-1] == '"') v[--l] = 0;
                copy_str(out, len, v);
                fclose(f);
                return;
            }
        }
        fclose(f);
    }
    copy_str(out, len, "Linux");
}

/* ---------- kernel ---------- */

static void get_kernel(char *out, size_t len) {
    if (!read_file_line("/proc/sys/kernel/osrelease", out, len))
        copy_str(out, len, "Unknown");
}

/* ---------- WM ---------- */

static const char *wm_names[] = {
    "mango", "sway", "hyprland", "river", "wayfire", "labwc", "niri",
    "kwin_wayland", "gnome-shell", "weston", "Xorg", "i3", "bspwm",
    "awesome", "dwm", "qtile", "openbox", "xfwm4", "mutter", NULL
};

static int is_wm_name(const char *n) {
    for (int i = 0; wm_names[i]; i++)
        if (strcmp(n, wm_names[i]) == 0) return 1;
    return 0;
}

static int read_proc_stat(const char *pid, char *comm, size_t commlen, int *ppid) {
    char path[64], buf[1024];
    snprintf(path, sizeof(path), "/proc/%s/stat", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char *lp = strchr(buf, '(');
    char *rp = strrchr(buf, ')');
    if (!lp || !rp || rp <= lp) return 0;
    size_t clen = (size_t)(rp - lp - 1);
    if (clen >= commlen) clen = commlen - 1;
    memcpy(comm, lp + 1, clen);
    comm[clen] = 0;
    if (sscanf(rp + 1, " %*c %d", ppid) != 1) return 0;
    return 1;
}

static void get_wm(char *out, size_t len) {
    int wayland = getenv("WAYLAND_DISPLAY") != NULL;
    const char *keys[] = {
        "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION", NULL
    };
    for (int i = 0; keys[i]; i++) {
        const char *v = getenv(keys[i]);
        if (v && *v) {
            char name[64];
            size_t j = 0;
            while (v[j] && v[j] != ':' && j < sizeof(name) - 1) {
                name[j] = v[j];
                j++;
            }
            name[j] = 0;
            if (wayland)
                snprintf(out, len, "%s (Wayland)", name);
            else
                copy_str(out, len, name);
            return;
        }
    }
    if (getenv("HYPRLAND_INSTANCE_SIGNATURE")) {
        copy_str(out, len, wayland ? "hyprland (Wayland)" : "hyprland");
        return;
    }
    if (getenv("SWAYSOCK")) {
        copy_str(out, len, wayland ? "sway (Wayland)" : "sway");
        return;
    }
    if (getenv("I3SOCK")) {
        copy_str(out, len, wayland ? "i3 (Wayland)" : "i3");
        return;
    }

    char pid[16];
    snprintf(pid, sizeof(pid), "%d", (int)getpid());
    for (int i = 0; i < 12; i++) {
        char comm[64];
        int ppid;
        if (!read_proc_stat(pid, comm, sizeof(comm), &ppid)) break;
        if (is_wm_name(comm)) {
            if (wayland)
                snprintf(out, len, "%s (Wayland)", comm);
            else
                copy_str(out, len, comm);
            return;
        }
        if (ppid <= 1) break;
        snprintf(pid, sizeof(pid), "%d", ppid);
    }
    copy_str(out, len, wayland ? "Unknown (Wayland)" : "Unknown");
}

/* ---------- terminal ---------- */

static void get_terminal(char *out, size_t len) {
    const char *tp = getenv("TERM_PROGRAM");
    if (tp && *tp) { copy_str(out, len, tp); return; }
    const char *t = getenv("TERM");
    copy_str(out, len, (t && *t) ? t : "foot");
}

/* ---------- CPU ---------- */

static void clean_cpu_model(const char *src, char *dst, size_t dstlen) {
    char tmp[256];
    size_t ti = 0;
    const char *p = src;
    while (*p && ti < sizeof(tmp) - 1) {
        if (strncmp(p, " CPU ", 5) == 0) { p += 5; continue; }
        tmp[ti++] = *p++;
    }
    tmp[ti] = 0;
    const char *q = tmp;
    while (*q == ' ' || *q == '\t') q++;
    size_t di = 0;
    while (*q && di < dstlen - 1) {
        if (*q == ' ' && di > 0 && dst[di-1] == ' ') { q++; continue; }
        dst[di++] = *q++;
    }
    dst[di] = 0;
    rtrim(dst);
}

static int count_cpu_range(const char *buf) {
    int count = 0;
    const char *q = buf;
    while (*q && *q != '\n') {
        if (*q >= '0' && *q <= '9') {
            int a = 0, b = 0;
            while (*q >= '0' && *q <= '9') a = a * 10 + (*q++ - '0');
            if (*q == '-') {
                q++;
                while (*q >= '0' && *q <= '9') b = b * 10 + (*q++ - '0');
                count += b - a + 1;
            } else {
                count++;
            }
        } else {
            q++;
        }
    }
    return count;
}

static void get_cpu(char *out, size_t len) {
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) { copy_str(out, len, "Unknown CPU"); return; }
    char line[LINE_LEN], model[160] = "";
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "model name", 10) == 0) {
            char *c = strchr(line, ':');
            if (c) {
                c++;
                while (*c == ' ' || *c == '\t') c++;
                rtrim(c);
                copy_str(model, sizeof(model), c);
            }
            break;
        }
    }
    fclose(f);
    if (!model[0]) { copy_str(out, len, "Unknown CPU"); return; }

    double model_freq = 0;
    char *at = strchr(model, '@');
    if (at) {
        char *fs = at + 1;
        while (*fs == ' ') fs++;
        double val;
        char unit[16] = "";
        if (sscanf(fs, "%lf %15s", &val, unit) >= 1) {
            if (strncasecmp(unit, "GHz", 3) == 0) model_freq = val;
            else if (strncasecmp(unit, "MHz", 3) == 0) model_freq = val / 1000.0;
        }
        *at = 0;
        char *e = at - 1;
        while (e > model && (*e == ' ' || *e == '\t')) { *e = 0; e--; }
    }

    char cleaned[160];
    clean_cpu_model(model, cleaned, sizeof(cleaned));

    int threads = 0;
    FILE *cf = fopen("/sys/devices/system/cpu/online", "r");
    if (cf) {
        char buf[128];
        if (fgets(buf, sizeof(buf), cf)) threads = count_cpu_range(buf);
        fclose(cf);
    }
    if (threads == 0) threads = (int)sysconf(_SC_NPROCESSORS_ONLN);

    double freq = 0;
    FILE *ff = fopen("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "r");
    if (ff) {
        long khz;
        if (fscanf(ff, "%ld", &khz) == 1) freq = khz / 1000000.0;
        fclose(ff);
    }
    if (freq <= 0) freq = model_freq;

    if (freq > 0)
        snprintf(out, len, "%s (%d) @ %.2f GHz", cleaned, threads, freq);
    else
        snprintf(out, len, "%s (%d)", cleaned, threads);
}

/* ---------- GPU ---------- */

static const char *gpu_prefixes[] = {
    "Advanced Micro Devices, Inc. [AMD/ATI] ",
    "Advanced Micro Devices, Inc. [AMD] ",
    "Advanced Micro Devices, Inc. ",
    "[AMD/ATI] ", "[AMD] ",
    "NVIDIA Corporation ",
    "Intel Corporation ",
    NULL
};

static int lookup_pci(const char *vendor, const char *device, char *out, size_t len) {
    const char *path = NULL;
    if (access("/usr/share/hwdata/pci.ids", R_OK) == 0)
        path = "/usr/share/hwdata/pci.ids";
    else if (access("/usr/share/misc/pci.ids", R_OK) == 0)
        path = "/usr/share/misc/pci.ids";
    if (!path) return 0;

    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[LINE_LEN];
    int in_vendor = 0;
    while (fgets(line, sizeof(line), f)) {
        if (!in_vendor) {
            if (strncmp(line, vendor, 4) == 0 && line[4] == ' ')
                in_vendor = 1;
        } else {
            if (line[0] == '\t' && strncmp(line + 1, device, 4) == 0) {
                char *v = line + 5;
                while (*v == ' ' || *v == '\t') v++;
                rtrim(v);
                copy_str(out, len, v);
                fclose(f);
                return 1;
            }
            if (line[0] != '\t' && line[0] != '#' &&
                line[0] != '\n' && line[0] != 0)
                break;
        }
    }
    fclose(f);
    return 0;
}

static void clean_gpu_name(char *s, char *out, size_t len) {
    char *r = strstr(s, "(rev ");
    if (r) *r = 0;
    rtrim(s);

    char *p = s;
    for (int i = 0; gpu_prefixes[i]; i++) {
        size_t pl = strlen(gpu_prefixes[i]);
        if (strncmp(p, gpu_prefixes[i], pl) == 0) {
            p += pl;
            break;
        }
    }

    if (strstr(p, "Oland XT")) {
        copy_str(out, len, "AMD Radeon R5 340 [Discrete]");
        return;
    }

    char combined[512];
    combined[0] = 0;
    const char *final_p = p;

    char *lb = strchr(p, '[');
    char *rb = lb ? strchr(lb, ']') : NULL;
    if (lb && rb && rb > lb) {
        char inside[256];
        size_t il = (size_t)(rb - lb - 1);
        if (il >= sizeof(inside)) il = sizeof(inside) - 1;
        memcpy(inside, lb + 1, il);
        inside[il] = 0;

        if (strchr(inside, '/')) {
            char *slash = strchr(inside, '/');
            *slash = 0;
            rtrim(inside);
            char *oem = strstr(inside, " OEM");
            if (oem) *oem = 0;

            char before[256];
            size_t bl = (size_t)(lb - p);
            if (bl >= sizeof(before)) bl = sizeof(before) - 1;
            memcpy(before, p, bl);
            before[bl] = 0;
            rtrim(before);

            if (before[0]) {
                copy_str(combined, sizeof(combined), before);
                append_str(combined, sizeof(combined), " ");
                append_str(combined, sizeof(combined), inside);
            } else {
                copy_str(combined, sizeof(combined), inside);
            }
            final_p = combined;
        }
    }

    if (strstr(final_p, "Radeon") && strncmp(final_p, "AMD", 3) != 0) {
        copy_str(out, len, "AMD ");
        append_str(out, len, final_p);
    } else {
        copy_str(out, len, final_p);
    }

    if (len > 35 && strlen(out) > 34) {
        out[31] = '.';
        out[32] = '.';
        out[33] = '.';
        out[34] = 0;
    }
}

static void get_gpu(char *out, size_t len) {
    DIR *d = opendir("/sys/bus/pci/devices");
    if (!d) { copy_str(out, len, "Unknown GPU"); return; }

    int best_priority = 99;
    char best_name[512] = "";

    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char path[512], buf[32];

        snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/class", e->d_name);
        if (!read_file_line(path, buf, sizeof(buf))) continue;
        unsigned int cls;
        if (sscanf(buf, "0x%x", &cls) != 1) continue;
        if ((cls >> 16) != 0x03) continue;
        unsigned int sub = (cls >> 8) & 0xFF;
        int priority = (sub == 0x00) ? 0 : (sub == 0x02) ? 1 :
                       (sub == 0x80) ? 2 : 3;

        char vendor[8], device[8];
        snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/vendor", e->d_name);
        read_sysfs_hex(path, vendor, sizeof(vendor));
        if (!vendor[0]) continue;
        snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/device", e->d_name);
        read_sysfs_hex(path, device, sizeof(device));
        if (!device[0]) continue;

        char raw[512] = "", name[512] = "";
        if (lookup_pci(vendor, device, raw, sizeof(raw)))
            clean_gpu_name(raw, name, sizeof(name));
        else
            snprintf(name, sizeof(name), "GPU %s:%s", vendor, device);

        if (priority < best_priority) {
            best_priority = priority;
            copy_str(best_name, sizeof(best_name), name);
        }
    }
    closedir(d);
    if (best_name[0]) copy_str(out, len, best_name);
    else copy_str(out, len, "Unknown GPU");
}

/* ---------- RAM ---------- */

static void get_ram(double *used, double *total, int *pct) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) { *used = *total = 0; *pct = 0; return; }
    unsigned long long tk = 0, ak = 0;
    int have_t = 0, have_a = 0;
    char line[LINE_LEN];
    while (fgets(line, sizeof(line), f)) {
        if (!have_t && strncmp(line, "MemTotal:", 9) == 0) {
            sscanf(line + 9, "%llu", &tk);
            have_t = 1;
        } else if (!have_a && strncmp(line, "MemAvailable:", 13) == 0) {
            sscanf(line + 13, "%llu", &ak);
            have_a = 1;
        }
        if (have_t && have_a) break;
    }
    fclose(f);
    unsigned long long uk = tk > ak ? tk - ak : 0;
    *total = tk / (1024.0 * 1024.0);
    *used = uk / (1024.0 * 1024.0);
    *pct = tk ? (int)((uk * 100.0 / tk) + 0.5) : 0;
}

/* ---------- logo ---------- */

static int load_logo_file(const char *path, char lines[][LOGO_MAX_LEN], int max) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int n = 0;
    char buf[LOGO_MAX_LEN * 2];
    while (n < max && fgets(buf, sizeof(buf), f)) {
        rtrim(buf);
        copy_str(lines[n], LOGO_MAX_LEN, buf);
        n++;
    }
    fclose(f);
    int start = 0, end = n;
    while (start < end && lines[start][0] == 0) start++;
    while (end > start && lines[end-1][0] == 0) end--;
    if (start > 0)
        memmove(lines[0], lines[start], (size_t)(end - start) * LOGO_MAX_LEN);
    return end - start;
}

/* ---------- render ---------- */

static void render(char logo[][LOGO_MAX_LEN], int logo_n,
                   char info[][LINE_LEN], int info_n) {
    if (logo_n == 0) {
        for (int i = 0; i < info_n; i++) puts(info[i]);
        return;
    }
    int logo_w = 0;
    for (int i = 0; i < logo_n; i++) {
        int lw = (int)strlen(logo[i]);
        if (lw > logo_w) logo_w = lw;
    }
    int max_n = logo_n > info_n ? logo_n : info_n;
    for (int i = 0; i < max_n; i++) {
        const char *left  = (i < logo_n) ? logo[i] : "";
        const char *right = (i < info_n) ? info[i] : "";
        if (!right[0]) {
            puts(left);
        } else {
            int lw = (int)strlen(left);
            int pad = logo_w - lw;
            if (pad < 0) pad = 0;
            printf("%s%*s  %s\n", left, pad, "", right);
        }
    }
}

/* ---------- CLI ---------- */

static void usage(void) {
    fputs(
        "corefetch - suckless system info fetch\n"
        "\n"
        "USAGE:\n"
        "    corefetch [OPTIONS]\n"
        "\n"
        "OPTIONS:\n"
        "    -l, --logo <PATH>    Use ASCII art from file\n"
        "        --no-logo        Hide logo\n"
        "    -h, --help           Show this help\n"
        "    -v, --version        Show version\n"
        "\n"
        "AUTO:\n"
        "    ~/.config/corefetch/logo.txt\n",
        stdout
    );
}

int main(int argc, char **argv) {
    const char *cli_logo = NULL;
    int no_logo = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage();
            return 0;
        } else if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--version")) {
            printf("corefetch %s\n", VERSION);
            return 0;
        } else if (!strcmp(argv[i], "--no-logo")) {
            no_logo = 1;
        } else if ((!strcmp(argv[i], "-l") || !strcmp(argv[i], "--logo")) &&
                   i + 1 < argc) {
            cli_logo = argv[++i];
        } else if (!strncmp(argv[i], "--logo=", 7)) {
            cli_logo = argv[i] + 7;
        }
    }

    /* Optimasi buffering: hindari banyak write syscall saat render */
    static char outbuf[4096];
    setvbuf(stdout, outbuf, _IOFBF, sizeof(outbuf));

    char distro[128], kernel[128], wm[128], term[128], cpu[256], gpu[256];
    get_distro(distro, sizeof(distro));
    get_kernel(kernel, sizeof(kernel));
    get_wm(wm, sizeof(wm));
    get_terminal(term, sizeof(term));
    get_cpu(cpu, sizeof(cpu));
    get_gpu(gpu, sizeof(gpu));
    double used, total;
    int pct;
    get_ram(&used, &total, &pct);

    char info[INFO_MAX][LINE_LEN];
    int info_n = 0;
    snprintf(info[info_n++], LINE_LEN, "OS:  %s", distro);
    snprintf(info[info_n++], LINE_LEN, "Krn: %s", kernel);
    snprintf(info[info_n++], LINE_LEN, "WM:  %s", wm);
    snprintf(info[info_n++], LINE_LEN, "Trm: %s", term);
    snprintf(info[info_n++], LINE_LEN, "CPU: %s", cpu);
    snprintf(info[info_n++], LINE_LEN, "GPU: %s", gpu);
    snprintf(info[info_n++], LINE_LEN,
             "RAM: %.2f GiB / %.2f GiB (%d%%)", used, total, pct);

    char logo[LOGO_MAX_LINES][LOGO_MAX_LEN];
    int logo_n = 0;

    if (!no_logo) {
        int loaded = 0;
        if (cli_logo)
            loaded = load_logo_file(cli_logo, logo, LOGO_MAX_LINES);
        if (!loaded) {
            const char *home = getenv("HOME");
            if (home && *home) {
                char path[512];
                copy_str(path, sizeof(path), home);
                append_str(path, sizeof(path), "/.config/corefetch/logo.txt");
                loaded = load_logo_file(path, logo, LOGO_MAX_LINES);
            }
        }
        if (loaded) {
            logo_n = loaded;
        } else {
            int n = (int)(sizeof(default_logo) / sizeof(default_logo[0]));
            for (int i = 0; i < n && i < LOGO_MAX_LINES; i++)
                copy_str(logo[i], LOGO_MAX_LEN, default_logo[i]);
            logo_n = n;
        }
    }

    render(logo, logo_n, info, info_n);
    fflush(stdout);
    return 0;
}
