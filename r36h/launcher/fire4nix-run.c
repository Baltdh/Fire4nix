/* Runs the Fire4Nix image on ROCKNIX, isolated from the system.
 *
 * Started as root by the Ports menu. It mounts the image in a private mount
 * and PID namespace, opens the Wayland socket and the gamepads, and only then
 * runs the browser as an ordinary user. No ROCKNIX library or driver is used.
 *
 * Usage: fire4nix-run IMAGE PROFILE_DIR [ADDRESS]
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <linux/input.h>
#include <linux/loop.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define USER_ID 1000
#define ROOT "/tmp/fire4nix-root"
#define HAS_BIT(bits, n) ((bits)[(n) / (8 * sizeof(long))] >> ((n) % (8 * sizeof(long))) & 1)

static void fail(const char *what) {
    fprintf(stderr, "fire4nix-run: %s: %s\n", what, strerror(errno));
    exit(70);
}

static int connect_wayland(void) {
    const char *dir = getenv("XDG_RUNTIME_DIR"), *name = getenv("WAYLAND_DISPLAY");
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    if (!dir) dir = "/var/run/0-runtime-dir";
    if (!name) name = "wayland-1";
    if (*name == '/') dir = "";
    int size = snprintf(address.sun_path, sizeof address.sun_path, "%s%s%s", dir, *dir ? "/" : "", name);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || size >= (int)sizeof address.sun_path || connect(fd, (void *)&address, sizeof address)) {
        fprintf(stderr, "fire4nix-run: compositor %s: %s\n", address.sun_path, strerror(errno));
        exit(69);
    }
    return fd;
}

/* Gamepads only, so the browser cannot read a keyboard. */
static void open_gamepads(char *list, size_t size) {
    DIR *dir = opendir("/dev/input");
    struct dirent *entry;
    size_t used = 0;
    list[0] = 0;
    while (dir && (entry = readdir(dir))) {
        char path[PATH_MAX], name[128] = "?";
        unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {0};
        if (strncmp(entry->d_name, "event", 5)) continue;
        snprintf(path, sizeof path, "/dev/input/%s", entry->d_name);
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !HAS_BIT(keys, BTN_SOUTH) ||
            !HAS_BIT(keys, BTN_EAST) || used + 12 > size) {
            close(fd);
            continue;
        }
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        fprintf(stderr, "fire4nix-run: gamepad %s (%s)\n", entry->d_name, name);
        used += snprintf(list + used, size - used, "%s%d", used ? "," : "", fd);
    }
    if (dir) closedir(dir);
    if (!used) fprintf(stderr, "fire4nix-run: no gamepad found\n");
}

static void mount_image(const char *image) {
    struct loop_config config = {.info = {.lo_flags = LO_FLAGS_READ_ONLY | LO_FLAGS_AUTOCLEAR}};
    char device[32];
    int loop = -1, control = open("/dev/loop-control", O_RDWR | O_CLOEXEC);
    int file = open(image, O_RDONLY | O_CLOEXEC);
    if (file < 0) fail(image);
    if (control < 0) fail("/dev/loop-control");
    config.fd = file;
    for (int attempt = 0; attempt < 20; attempt++) {
        int number = ioctl(control, LOOP_CTL_GET_FREE);
        if (number < 0) fail("no free loop device");
        snprintf(device, sizeof device, "/dev/loop%d", number);
        loop = open(device, O_RDONLY | O_CLOEXEC);
        if (loop >= 0 && ioctl(loop, LOOP_CONFIGURE, &config) == 0) break;
        if (loop >= 0) close(loop);
        loop = -1;
        usleep(50000);
    }
    if (loop < 0) fail("could not attach the image");
    if (mkdir(ROOT, 0755) && errno != EEXIST) fail(ROOT);
    if (mount(device, ROOT, "squashfs", MS_RDONLY | MS_NODEV | MS_NOSUID, NULL)) fail("could not mount the image");
    /* The mount now keeps the loop device alive; it is released with it. */
    close(loop);
    close(file);
    close(control);
}

static void bind_path(const char *from, const char *to, unsigned long flags) {
    if (mount(from, to, NULL, MS_BIND | MS_REC, NULL)) fail(to);
    if (flags && mount(NULL, to, NULL, MS_REMOUNT | MS_BIND | flags, NULL)) fail(to);
}

static void build_dev(void) {
    static const char *const nodes[] = {"null", "zero", "full", "random", "urandom", "tty"};
    char from[64], to[96];
    if (mount("tmpfs", ROOT "/dev", "tmpfs", MS_NOSUID, "mode=755,size=64k")) fail("/dev");
    for (size_t i = 0; i < sizeof nodes / sizeof *nodes; i++) {
        snprintf(from, sizeof from, "/dev/%s", nodes[i]);
        snprintf(to, sizeof to, ROOT "/dev/%s", nodes[i]);
        close(open(to, O_CREAT | O_WRONLY | O_CLOEXEC, 0666));
        bind_path(from, to, 0);
    }
    mkdir(ROOT "/dev/shm", 01777);
    mkdir(ROOT "/dev/pts", 0755);
    if (mount("tmpfs", ROOT "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777")) fail("/dev/shm");
    if (mount("devpts", ROOT "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "newinstance,ptmxmode=0666,mode=620"))
        fail("/dev/pts");
    if (symlink("pts/ptmx", ROOT "/dev/ptmx") || symlink("/proc/self/fd", ROOT "/dev/fd")) fail("/dev links");
}

static void build_root(const char *profile) {
    build_dev();
    if (mount("proc", ROOT "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL)) fail("/proc");
    bind_path("/sys", ROOT "/sys", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC);
    if (mount("tmpfs", ROOT "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777")) fail("/tmp");
    if (mount("tmpfs", ROOT "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=755")) fail("/run");
    mkdir(ROOT "/run/user", 0700);
    if (chown(ROOT "/run/user", USER_ID, USER_ID)) fail("/run/user");
    bind_path(profile, ROOT "/home/fire4nix", MS_NOSUID | MS_NODEV);
    if (access("/etc/resolv.conf", R_OK) == 0) bind_path("/etc/resolv.conf", ROOT "/etc/resolv.conf", 0);
    if (access("/etc/localtime", R_OK) == 0) bind_path("/etc/localtime", ROOT "/etc/localtime", 0);

    if (chdir(ROOT) || syscall(SYS_pivot_root, ".", ".") || umount2(".", MNT_DETACH) || chdir("/"))
        fail("pivot_root");
}

static void set_limits(void) {
    for (int capability = 0; capability <= 63; capability++) prctl(PR_CAPBSET_DROP, capability, 0, 0, 0);
    if (setgroups(0, NULL) || setresgid(USER_ID, USER_ID, USER_ID) || setresuid(USER_ID, USER_ID, USER_ID))
        fail("could not drop root");
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) fail("no_new_privs");
}

static void run_browser(int wayland, const char *pads, const char *address) {
    char socket_number[16];
    const char *debug = getenv("FIRE4NIX_G_MESSAGES");
    char *messages = debug ? strdup(debug) : NULL;
    snprintf(socket_number, sizeof socket_number, "%d", wayland);
    clearenv();
    setenv("PATH", "/usr/bin:/bin", 1);
    setenv("HOME", "/home/fire4nix", 1);
    setenv("USER", "fire4nix", 1);
    setenv("LANG", "C.UTF-8", 1);
    setenv("LANGUAGE", "pt_BR:pt", 1);
    setenv("XDG_RUNTIME_DIR", "/run/user", 1);
    setenv("GDK_BACKEND", "wayland", 1);
    setenv("GSETTINGS_BACKEND", "memory", 1);
    setenv("GIO_USE_VFS", "local", 1);
    setenv("NO_AT_BRIDGE", "1", 1);
    setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", 1);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    setenv("GALLIUM_DRIVER", "softpipe", 1);
    setenv("WAYLAND_SOCKET", socket_number, 1);
    setenv("FIRE4NIX_INPUT_FDS", pads, 1);
    if (messages) setenv("G_MESSAGES_DEBUG", messages, 1);
    execl("/usr/bin/fire4nix", "fire4nix", address, (char *)NULL);
    fail("/usr/bin/fire4nix");
}

static pid_t browser;
static void forward(int number) { if (browser > 0) kill(browser, number); }

static int exit_code(int status) {
    return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}

int main(int argc, char **argv) {
    char pads[256];
    int status = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: fire4nix-run IMAGE PROFILE_DIR [ADDRESS]\n");
        return 64;
    }
    if (geteuid() != 0) {
        fprintf(stderr, "fire4nix-run: must be started by the Ports menu (root)\n");
        return 77;
    }
    int wayland = connect_wayland();
    open_gamepads(pads, sizeof pads);
    if (chown(argv[2], USER_ID, USER_ID)) fail(argv[2]);
    if (unshare(CLONE_NEWNS | CLONE_NEWPID | CLONE_NEWIPC)) fail("unshare");
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) fail("private mounts");

    pid_t init = fork();
    if (init < 0) fail("fork");
    if (init == 0) {
        /* PID 1 of the namespace. If the exit hotkey kills the parent, this
         * dies too and the kernel ends every browser process with it. */
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        mount_image(argv[1]);
        build_root(argv[2]);
        browser = fork();
        if (browser < 0) fail("fork");
        if (browser == 0) {
            set_limits();
            run_browser(wayland, pads, argc > 3 ? argv[3] : NULL);
        }
        signal(SIGTERM, forward);
        signal(SIGINT, forward);
        for (;;) {
            pid_t ended = wait(&status);
            if (ended == browser) _exit(exit_code(status));
            if (ended < 0 && errno != EINTR) _exit(70);
        }
    }
    browser = init;
    signal(SIGTERM, forward);
    signal(SIGINT, forward);
    while (waitpid(init, &status, 0) < 0)
        if (errno != EINTR) return 70;
    return exit_code(status);
}
