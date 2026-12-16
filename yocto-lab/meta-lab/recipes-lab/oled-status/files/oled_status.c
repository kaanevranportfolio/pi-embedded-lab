/*
 * oled_status: shows system status on an SH1106 128x64 OLED over I2C.
 * No driver, no library: raw SH1106 commands through /dev/i2c-N.
 * Reads only from RAM (/proc, /sys, getifaddrs), so it never writes the SD card.
 *
 * Line 0 is a fixed header (hostname, time); below it a longer list scrolls up pixel by pixel,
 * pausing whenever a text row is aligned.
 *
 * Usage: oled_status [-b /dev/i2c-1] [-a 0x3c] [-i data_s] [-p pause_ms] [-s step_ms] [-1] [-n]
 *   -1  draw once and exit      -n  no I2C: print the frame as ASCII art (test on a PC)
 */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <linux/i2c-dev.h>
#include <net/if.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define W 128
#define H 64
#define PAGES (H / 8)
#define SH1106_COL_OFFSET 2 /* SH1106 RAM is 132 columns wide, the glass shows 2..129 */

static uint8_t fb[PAGES][W];
static int i2c_fd = -1;
static volatile sig_atomic_t stop;

/* 5x7 ASCII font, characters 0x20..0x7e, one byte per column, LSB = top row */
static const uint8_t font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},{0x2A,0x1C,0x7F,0x1C,0x2A},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},{0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F},{0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},{0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},{0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08},{0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},{0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00},{0x00,0x41,0x36,0x08,0x00},{0x08,0x04,0x08,0x10,0x08},
};

static int i2c_send(uint8_t ctrl, const uint8_t *buf, size_t len)
{
    uint8_t msg[1 + W + 4];
    if (len > sizeof msg - 1) return -1;
    msg[0] = ctrl;
    memcpy(msg + 1, buf, len);
    return write(i2c_fd, msg, len + 1) == (ssize_t)(len + 1) ? 0 : -1;
}

static int cmds(const uint8_t *c, size_t n) { return i2c_send(0x00, c, n); }

static int sh1106_init(void)
{
    static const uint8_t init[] = {
        0xAE,       /* display off */
        0xD5, 0x80, /* clock divide */
        0xA8, 0x3F, /* multiplex 64 */
        0xD3, 0x00, /* display offset 0 */
        0x40,       /* start line 0 */
        0xAD, 0x8B, /* SH1106: DC-DC (charge pump) on */
        0xA1,       /* segment remap: column 127 -> SEG0 */
        0xC8,       /* COM scan direction remapped */
        0xDA, 0x12, /* COM pins */
        0x81, 0x80, /* contrast */
        0xD9, 0x22, /* pre-charge */
        0xDB, 0x35, /* VCOM deselect level */
        0xA4,       /* show RAM content */
        0xA6,       /* normal, not inverted */
    };
    if (cmds(init, sizeof init)) return -1;
    usleep(100000);
    static const uint8_t on[] = {0xAF};
    return cmds(on, 1);
}

static int sh1106_flush(void)
{
    for (int p = 0; p < PAGES; p++) {
        uint8_t addr[] = {(uint8_t)(0xB0 + p), (uint8_t)(SH1106_COL_OFFSET & 0x0F),
                          (uint8_t)(0x10 | (SH1106_COL_OFFSET >> 4))};
        if (cmds(addr, sizeof addr) || i2c_send(0x40, fb[p], W)) return -1;
    }
    return 0;
}

/* Virtual screen: line 0 of the panel is a fixed header, the other 7 text rows (56 px)
 * are a window that scrolls pixel by pixel over a longer list of lines (vl). */
#define MAXL 24
#define WIN_Y 8              /* first scrolling pixel row on the panel */
#define WIN_H (H - WIN_Y)    /* 56 px = 7 text rows */
static uint8_t vl[MAXL][W];  /* one 8 px text row per entry, same layout as a page */
static int nl;               /* lines used in vl */

static void text_row(uint8_t *row, const char *s)
{
    memset(row, 0, W);
    for (int x = 0; *s && x + 5 <= W; s++, x += 6) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c > 0x7E) c = '?';
        memcpy(&row[x], font5x7[c - 0x20], 5);
    }
}

static void add_line(const char *s)
{
    if (nl < MAXL) text_row(vl[nl++], s);
}

/* Height of the loop: all lines plus one empty row as a gap before the list repeats. */
static int loop_h(void) { return nl > WIN_H / 8 ? (nl + 1) * 8 : nl * 8; }

static int vbit(int y, int x)
{
    int l = y / 8;
    return l < nl ? (vl[l][x] >> (y % 8)) & 1 : 0;
}

/* Copy the window starting at virtual pixel row off into panel pages 1..7. */
static void compose(int off)
{
    int T = loop_h();
    for (int p = WIN_Y / 8; p < PAGES; p++)
        for (int x = 0; x < W; x++) {
            uint8_t v = 0;
            for (int b = 0; b < 8; b++) {
                int y = p * 8 + b - WIN_Y + off;
                if (T) y %= T;
                if (vbit(y, x)) v |= (uint8_t)(1 << b);
            }
            fb[p][x] = v;
        }
}

static void print_ascii(void)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) putchar(fb[y / 8][x] & (1 << (y % 8)) ? '#' : '.');
        putchar('\n');
    }
}

static void if_addr(const char *ifname, char *out, size_t n)
{
    struct ifaddrs *ifa, *i;
    snprintf(out, n, "-");
    if (getifaddrs(&ifa)) return;
    for (i = ifa; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !strcmp(i->ifa_name, ifname)) {
            inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, out, n);
            break;
        }
    freeifaddrs(ifa);
}

/* WiFi clients: complete ARP entries (flags 0x2) on the interface. Appears as soon as the
 * client gets DHCP; disappears only when the kernel expires the entry (a few minutes). */
static int arp_clients(const char *ifname, char *first, size_t fn)
{
    FILE *f = fopen("/proc/net/arp", "r");
    char l[256], ip[64], hw[64], mask[64], dev[64];
    unsigned type, flags;
    int n = 0;
    if (!f) return -1;
    if (!fgets(l, sizeof l, f)) { fclose(f); return -1; } /* header */
    while (fgets(l, sizeof l, f))
        if (sscanf(l, "%63s 0x%x 0x%x %63s %63s %63s", ip, &type, &flags, hw, mask, dev) == 6 &&
            (flags & 0x2) && !strcmp(dev, ifname)) {
            if (!n && first) snprintf(first, fn, "%s", ip);
            n++;
        }
    fclose(f);
    return n;
}

/* Bluetooth PAN clients: bnepN ports attached to the bridge (exact, changes instantly). */
static int bridge_ports(const char *br)
{
    char path[128];
    struct dirent *e;
    int n = 0;
    snprintf(path, sizeof path, "/sys/class/net/%s/brif", br);
    DIR *d = opendir(path);
    if (!d) return -1;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') n++;
    closedir(d);
    return n;
}

static long read_long(const char *path)
{
    FILE *f = fopen(path, "r");
    long v = -1;
    if (f) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); }
    return v;
}

/* Sectors written to partition N of the card since boot (field 7), -1 if unknown. */
static long sd_written_kb(int part)
{
    char path[64], buf[256];
    unsigned long v[7];
    snprintf(path, sizeof path, "/sys/block/mmcblk0/mmcblk0p%d/stat", part);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int ok = fgets(buf, sizeof buf, f) &&
             sscanf(buf, "%lu %lu %lu %lu %lu %lu %lu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7;
    fclose(f);
    return ok ? (long)(v[6] / 2) : -1; /* 512 B sectors -> KB */
}

/* Undervoltage flag of the rpi_volt hwmon: 1 = low now, 0 = ok, -1 = no sensor. */
static int undervolt(void)
{
    char path[96], name[32];
    for (int i = 0; i < 8; i++) {
        snprintf(path, sizeof path, "/sys/class/hwmon/hwmon%d/name", i);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        int is = fgets(name, sizeof name, f) && !strncmp(name, "rpi_volt", 8);
        fclose(f);
        if (is) {
            snprintf(path, sizeof path, "/sys/class/hwmon/hwmon%d/in0_lcrit_alarm", i);
            return (int)read_long(path);
        }
    }
    return -1;
}

/* Header (fixed) into fb[0], the scrolling list into vl. Reads only RAM. */
static void render(void)
{
    char host[64] = "?", a[64], pc[64], line[64]; /* rows clip to 21 characters */
    double up = 0, l1 = 0;
    FILE *f;
    struct statvfs root, data;
    struct utsname u;
    time_t now = time(NULL);
    int c;

    gethostname(host, sizeof host);
    strftime(a, sizeof a, "%H:%M:%S", gmtime(&now));
    snprintf(line, sizeof line, "%-12.12s %.8s", host, a);
    text_row(fb[0], line);
    for (int x = 0; x < W; x += 2) fb[0][x] |= 0x80; /* dotted rule under the header */

    nl = 0;
    if_addr("wlan0", a, sizeof a);
    pc[0] = 0;
    c = arp_clients("wlan0", pc, sizeof pc);
    snprintf(line, sizeof line, "WiFi %.15s PC:%d", a, c < 0 ? 0 : c);
    add_line(line);
    if (c > 0) { snprintf(line, sizeof line, " > %.18s", pc); add_line(line); }
    if_addr("pan0", a, sizeof a);
    c = bridge_ports("pan0");
    snprintf(line, sizeof line, "BT   %.15s PC:%d", a, c < 0 ? 0 : c);
    add_line(line);
    pc[0] = 0;
    if (c > 0 && arp_clients("pan0", pc, sizeof pc) > 0) {
        snprintf(line, sizeof line, " > %.18s", pc);
        add_line(line);
    }

    if ((f = fopen("/proc/uptime", "r"))) { if (fscanf(f, "%lf", &up) != 1) up = 0; fclose(f); }
    long s = (long)up;
    snprintf(line, sizeof line, "up %ldd %02ldh %02ldm %02lds", s / 86400, s / 3600 % 24, s / 60 % 60, s % 60);
    add_line(line);

    long t = read_long("/sys/class/thermal/thermal_zone0/temp");
    if ((f = fopen("/proc/loadavg", "r"))) { if (fscanf(f, "%lf", &l1) != 1) l1 = 0; fclose(f); }
    if (t >= 0) snprintf(line, sizeof line, "CPU %ld.%ldC load %.2f", t / 1000, t % 1000 / 100, l1);
    else snprintf(line, sizeof line, "load %.2f", l1);
    add_line(line);
    long mhz = read_long("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
    if (mhz > 0) { snprintf(line, sizeof line, "CPU %ld MHz", mhz / 1000); add_line(line); }

    int uv = undervolt();
    if (uv >= 0) add_line(uv ? "Power: UNDERVOLT!" : "Power: OK");

    if ((f = fopen("/proc/meminfo", "r"))) {
        long total = 0, avail = 0; char k[32]; long v;
        while (fscanf(f, "%31s %ld kB\n", k, &v) == 2) {
            if (!strcmp(k, "MemTotal:")) total = v;
            else if (!strcmp(k, "MemAvailable:")) avail = v;
        }
        fclose(f);
        snprintf(line, sizeof line, "RAM %ld/%ld MB", (total - avail) / 1024, total / 1024);
        add_line(line);
    }

    const char *rs = statvfs("/", &root) ? "?" : (root.f_flag & ST_RDONLY) ? "ro" : "RW";
    snprintf(line, sizeof line, "root %s", rs);
    add_line(line);
    if (!statvfs("/data", &data) && data.f_blocks) {
        snprintf(line, sizeof line, "data %lu%% of %lu MB",
                 (unsigned long)(100 - data.f_bavail * 100 / data.f_blocks),
                 (unsigned long)(data.f_blocks * data.f_frsize >> 20));
        add_line(line);
    }

    long w1 = sd_written_kb(1), w2 = sd_written_kb(2), w3 = sd_written_kb(3);
    if (w1 >= 0 && w2 >= 0) {
        snprintf(line, sizeof line, "SD wr boot %ld root %ld", w1, w2);
        add_line(line);
        if (w3 >= 0) { snprintf(line, sizeof line, "SD wr data %ld KB", w3); add_line(line); }
    }

    if (!uname(&u)) {
        snprintf(line, sizeof line, "%.6s %.14s", u.machine, u.release);
        add_line(line);
    }
    strftime(line, sizeof line, "%Y-%m-%d UTC", gmtime(&now));
    add_line(line);
}

static void on_signal(int sig) { (void)sig; stop = 1; }

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
    const char *bus = "/dev/i2c-1";
    int addr = 0x3C, interval = 1, once = 0, dry = 0, pause_ms = 1500, step_ms = 60, opt;

    while ((opt = getopt(argc, argv, "b:a:i:p:s:1n")) != -1) {
        switch (opt) {
        case 'b': bus = optarg; break;
        case 'a': addr = (int)strtol(optarg, NULL, 0); break;
        case 'i': interval = atoi(optarg) > 0 ? atoi(optarg) : 1; break;
        case 'p': pause_ms = atoi(optarg) >= 0 ? atoi(optarg) : 1500; break;
        case 's': step_ms = atoi(optarg) > 0 ? atoi(optarg) : 60; break;
        case '1': once = 1; break;
        case 'n': dry = 1; once = 1; break;
        default:
            fprintf(stderr, "usage: %s [-b /dev/i2c-1] [-a 0x3c] [-i data_s] [-p pause_ms] [-s step_ms] [-1] [-n]\n", argv[0]);
            return 2;
        }
    }

    if (dry) {
        render();
        compose(0);
        print_ascii();
        printf("\n%d lines in the scroll list:\n", nl);
        for (int l = 0; l < nl; l++) {
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < W; x++) putchar(vl[l][x] & (1 << y) ? '#' : '.');
                putchar('\n');
            }
        }
        return 0;
    }

    if ((i2c_fd = open(bus, O_RDWR)) < 0) { fprintf(stderr, "oled_status: open %s: %s\n", bus, strerror(errno)); return 1; }
    if (ioctl(i2c_fd, I2C_SLAVE, addr) < 0) { fprintf(stderr, "oled_status: address 0x%02x: %s\n", addr, strerror(errno)); return 1; }
    if (sh1106_init()) { fprintf(stderr, "oled_status: no answer from SH1106 at 0x%02x on %s\n", addr, bus); return 1; }
    printf("oled_status: SH1106 at 0x%02x on %s, data every %d s, scroll step %d ms, pause %d ms\n",
           addr, bus, interval, step_ms, pause_ms);
    fflush(stdout);

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    int off = 0;
    long next_data = 0;
    do {
        long t = now_ms();
        if (t >= next_data) { render(); next_data = t + interval * 1000L; }
        compose(off);
        if (sh1106_flush()) { fprintf(stderr, "oled_status: I2C write failed\n"); return 1; }
        if (once) break;
        int T = loop_h();
        if (nl <= WIN_H / 8 || T == 0) { off = 0; usleep(250000); continue; } /* fits: no scroll */
        /* stop briefly whenever a text row is aligned with the top of the window */
        usleep((useconds_t)((off % 8 == 0 ? pause_ms : step_ms) * 1000));
        off = (off + 1) % T;
    } while (!stop);

    if (!once) { static const uint8_t off_cmd[] = {0xAE}; cmds(off_cmd, 1); } /* blank the panel on stop */
    close(i2c_fd);
    return 0;
}
