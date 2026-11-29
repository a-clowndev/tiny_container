// SPDX-License-Identifier: GPL-3.0-or-later
// Tiny Container Root Edition: privileged setup only; guest always runs as app UID.
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define APP_DIR "/data/user/0/io.github.ariopratomo.tinycontainerroot"
static volatile sig_atomic_t stopping;
static void stop_signal(int sig) { stopping = sig; }
static void fail(const char *step) {
    fprintf(stderr, "tcroot: %s: %s\n", step, strerror(errno));
    _exit(1);
}
static void require(bool ok, const char *step) {
    if (!ok) { errno = EPERM; fail(step); }
}
static bool ascii_alnum(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}
static bool valid_code(const char *code) {
    size_t n = strlen(code);
    if (n < 1 || n > 64 || !ascii_alnum(code[0])) return false;
    for (size_t i = 1; i < n; i++)
        if (!ascii_alnum(code[i]) && code[i] != '-' && code[i] != '_') return false;
    return strcmp(code, "files") && strcmp(code, "cache") && strcmp(code, "code_cache") &&
           strcmp(code, "shared_prefs") && strcmp(code, "databases") && strcmp(code, "no_backup");
}
static bool parse_uid(const char *s, uid_t *uid) {
    // Android owner user, ordinary app UIDs only (no system or isolated UID).
    if (strlen(s) != 5 || s[0] == '0') return false;
    unsigned int n = 0;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        n = n * 10 + (unsigned)(*p - '0');
    }
    if (n < 10000 || n > 19999) return false;
    *uid = (uid_t)n;
    return true;
}
static int dir_at(int parent, const char *name) {
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) fail(name);
    return fd;
}
static void owned_by(int fd, uid_t uid) {
    struct stat st;
    if (fstat(fd, &st) < 0) fail("stat directory");
    require(st.st_uid == uid && S_ISDIR(st.st_mode), "directory owner mismatch");
}
static void enforcing(void) {
    char c = 0;
    int fd = open("/sys/fs/selinux/enforce", O_RDONLY | O_CLOEXEC);
    if (fd < 0) fail("read SELinux status");
    ssize_t n = read(fd, &c, 1);
    close(fd);
    require(n == 1 && c == '1', "SELinux must be enforcing");
}
static void private_namespaces(void) {
    if (unshare(CLONE_NEWNS | CLONE_NEWPID | CLONE_NEWIPC | CLONE_NEWUTS) < 0)
        fail("kernel namespaces (SELinux/kernel/root manager may prohibit this)");
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) < 0) fail("private propagation");
}
// Mount using pinned directory descriptors. Do not traverse guest-controlled symlinks as root.
static void mount_fd(int fd, const char *source, const char *type,
                     unsigned long flags, const char *options) {
    char path[64];
    snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    if (mount(source, path, type, flags, options) < 0) fail(type);
}
static void mount_at(int root, const char *name, const char *source, const char *type,
                     unsigned long flags, const char *opts) {
    int fd = dir_at(root, name);
    mount_fd(fd, source, type, flags, opts);
    close(fd);
}
static void make_dir(int parent, const char *name, mode_t mode) {
    if (mkdirat(parent, name, mode) < 0) fail(name);
}
static void make_device(int dev, const char *name, unsigned major, unsigned minor) {
    if (mknodat(dev, name, S_IFCHR | 0666, makedev(major, minor)) < 0) fail(name);
}
static void link_at(int parent, const char *target, const char *name) {
    if (symlinkat(target, parent, name) < 0) fail(name);
}
static void setup_mounts(int root, uid_t uid) {
    const unsigned long restricted = MS_NOSUID | MS_NODEV | MS_NOEXEC;
    mount_at(root, "proc", "proc", "proc", restricted | MS_RDONLY, NULL);
    mount_at(root, "sys", "tmpfs", "tmpfs", restricted | MS_RDONLY, "size=64k,mode=0555");
    mount_at(root, "tmp", "tmpfs", "tmpfs", restricted, "size=256m,mode=1777");
    mount_at(root, "run", "tmpfs", "tmpfs", restricted, "size=32m,mode=0755");
    mount_at(root, "dev", "tmpfs", "tmpfs", MS_NOSUID | MS_NOEXEC, "size=16m,mode=0755");
    int dev = dir_at(root, "dev");
    make_device(dev, "null", 1, 3);
    make_device(dev, "zero", 1, 5);
    make_device(dev, "random", 1, 8);
    make_device(dev, "urandom", 1, 9);
    make_device(dev, "tty", 5, 0);
    make_dir(dev, "pts", 0755);
    make_dir(dev, "shm", 0777);
    int pts = dir_at(dev, "pts");
    char options[96];
    snprintf(options, sizeof options, "newinstance,ptmxmode=0666,mode=0620,gid=%u", (unsigned)uid);
    mount_fd(pts, "devpts", "devpts", MS_NOSUID | MS_NOEXEC, options);
    close(pts);
    mount_at(dev, "shm", "tmpfs", "tmpfs", restricted, "size=128m,mode=1777");
    link_at(dev, "pts/ptmx", "ptmx");
    link_at(dev, "/proc/self/fd", "fd");
    link_at(dev, "/proc/self/fd/0", "stdin");
    link_at(dev, "/proc/self/fd/1", "stdout");
    link_at(dev, "/proc/self/fd/2", "stderr");
    close(dev);
    int run = dir_at(root, "run");
    make_dir(run, "tiny-user", 0700);
    if (fchownat(run, "tiny-user", uid, uid, AT_SYMLINK_NOFOLLOW) < 0) fail("runtime directory");
    close(run);
}
static void drop_privilege(uid_t uid) {
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0 ||
        prctl(PR_SET_KEEPCAPS, 0, 0, 0, 0) < 0) fail("disable privilege gains");
    if (setgroups(0, NULL) < 0 || setresgid(uid, uid, uid) < 0 ||
        setresuid(uid, uid, uid) < 0) fail("drop uid/gid");
    struct __user_cap_header_struct header = { _LINUX_CAPABILITY_VERSION_3, 0 };
    struct __user_cap_data_struct caps[2] = {{0}, {0}};
    if (syscall(SYS_capset, &header, caps) < 0 ||
        syscall(SYS_capget, &header, caps) < 0) fail("clear capabilities");
    require(getuid() == uid && geteuid() == uid && getgid() == uid && getegid() == uid &&
            getgroups(0, NULL) == 0 && !caps[0].effective && !caps[1].effective &&
            !caps[0].permitted && !caps[1].permitted && !caps[0].inheritable &&
            !caps[1].inheritable && prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1,
            "privilege drop verification");
}
static void install_handlers(void) {
    struct sigaction action = {0};
    action.sa_handler = stop_signal;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGHUP, &action, NULL) || sigaction(SIGTERM, &action, NULL))
        fail("signal handler");
    // Ctrl-C belongs to the interactive workload, not the supervisor.
    if (signal(SIGINT, SIG_IGN) == SIG_ERR) fail("interrupt handler");
}
static void close_extra_fds(int keep) {
    long max = sysconf(_SC_OPEN_MAX);
    if (max < 0) max = 65536;
    for (long i = 3; i < max; i++) if (i != keep) close((int)i);
}
static void watch_parent(int fd) {
    struct pollfd p = { .fd = fd, .events = POLLIN };
    int n = poll(&p, 1, 0);
    require(n == 0, "launcher disappeared");
}
static void guest(int root, uid_t uid, bool check, int parent_watch) {
    // This child is PID 1 in a new PID namespace. No host files are mounted into it.
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) < 0) fail("parent death signal");
    watch_parent(parent_watch);
    if (sethostname("tiny-root", 9) < 0) fail("guest hostname");
    umask(0);
    setup_mounts(root, uid);
    if (fchdir(root) < 0 || chroot(".") < 0 || chdir("/") < 0) fail("chroot");
    close_extra_fds(parent_watch);
    drop_privilege(uid);
    // Credential changes clear PDEATHSIG; restore it after dropping privileges.
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) < 0) fail("guest parent death signal");
    watch_parent(parent_watch);
    close(parent_watch);
    umask(077);
    if (check) {
        require(access("/bin/sh", X_OK) == 0, "guest shell not executable");
        puts("tcroot: namespace, mount and privilege-drop checks passed");
        fflush(stdout);
        _exit(0);
    }
    install_handlers();
    pid_t shell = fork();
    if (shell < 0) fail("guest shell fork");
    if (shell == 0) {
        signal(SIGHUP, SIG_DFL); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
        const char *home = access("/root", W_OK | X_OK) == 0 ? "/root" : "/tmp";
        char home_env[32];
        snprintf(home_env, sizeof home_env, "HOME=%s", home);
        if (chdir(home) < 0) fail("guest home");
        char *argv[] = {"/bin/sh", "-i", NULL};
        char *env[] = {"PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
            home_env, "TERM=xterm-256color", "LANG=C.UTF-8", "TMPDIR=/tmp",
            "XDG_RUNTIME_DIR=/run/tiny-user", NULL};
        execve(argv[0], argv, env);
        fail("exec guest shell");
    }
    int status = 0;
    for (;;) {
        // Exiting namespace PID 1 terminates all remaining tasks in this namespace.
        if (stopping) _exit(128 + stopping);
        pid_t pid = waitpid(-1, &status, 0);
        if (pid == shell) _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
        if (pid < 0 && errno != EINTR) fail("reap guest processes");
    }
}
int main(int argc, char **argv) {
    uid_t uid;
    if (argc != 4 || (strcmp(argv[1], "validate") && strcmp(argv[1], "check") &&
            strcmp(argv[1], "shell")) || !valid_code(argv[2]) || !parse_uid(argv[3], &uid)) {
        fputs("usage: tcroot {validate|check|shell} CONTAINER APP_UID\n", stderr);
        return 2;
    }
    if (!strcmp(argv[1], "validate")) return 0; // pure parser; no privilege or filesystem needed
    require(getuid() == 0 && geteuid() == 0, "root authorization required");
    enforcing();
    int app = dir_at(AT_FDCWD, APP_DIR);
    owned_by(app, uid);
    int root = dir_at(app, argv[2]);
    close(app);
    owned_by(root, uid);
    if (flock(root, LOCK_EX | LOCK_NB) < 0) fail("container already running");
    const char *dirs[] = {"dev", "proc", "sys", "tmp", "run", "etc", "usr"};
    for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; ++i) close(dir_at(root, dirs[i]));
    install_handlers();
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) < 0) fail("launcher parent death signal");
    private_namespaces();
    int watchdog[2];
    if (pipe2(watchdog, O_CLOEXEC) < 0) fail("watchdog pipe");
    pid_t child = fork();
    if (child < 0) fail("namespace init fork");
    if (child == 0) {
        close(watchdog[1]);
        guest(root, uid, !strcmp(argv[1], "check"), watchdog[0]);
    }
    close(watchdog[0]);
    int status;
    for (;;) {
        if (stopping) (void)kill(child, SIGKILL);
        if (waitpid(child, &status, 0) == child) break;
        if (errno != EINTR) fail("wait for guest");
    }
    close(watchdog[1]);
    close(root);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
