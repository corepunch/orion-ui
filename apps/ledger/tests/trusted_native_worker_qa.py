"""Private Linux qualification of the pinned headless native worker.

No endpoint, deployment, or fallback. Build artifacts must be trusted by the
operator before packaging. The input/output directory is transient and no
host directory other than the immutable bundle and private work is mounted.
"""
from __future__ import annotations

import argparse
import ctypes
import errno
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import stat
import subprocess
import tempfile

PROFILE = "nz-2026"
APP = Path(__file__).resolve().parents[1]
BWRAP = Path("/usr/bin/bwrap")
MAX_BYTES = 128 * 1024
MAX_BUNDLE_BYTES = 256 * 1024 * 1024
MAX_FILES = 1024
# Deny by default, including network, process creation, ptrace, namespace,
# mount, device ioctls, keyrings, signals to other processes and io_uring.
# execve is required for bwrap's initial exec. No shell/external tool is mounted.
SYSCALLS = """
read write close open openat newfstatat fstat stat lstat statx lseek pread64
pwrite64 readv writev access faccessat faccessat2 readlink readlinkat getcwd
getdents64 mmap mprotect munmap mremap madvise brk arch_prctl set_tid_address
set_robust_list rseq rt_sigaction rt_sigprocmask rt_sigreturn sigaltstack
getpid gettid getuid geteuid getgid getegid getrandom clock_gettime gettimeofday
time clock_nanosleep nanosleep sched_yield futex uname fcntl flock fsync
fdatasync ftruncate rename renameat renameat2 unlink unlinkat mkdir mkdirat
rmdir link linkat chmod fchmod umask prlimit64 getrlimit execve exit exit_group
""".split()


def canonical(v):
    return json.dumps(v, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()


def sha(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def filter_bpf(path):
    # libseccomp is a build-time tool, not mounted in the worker.
    lib = ctypes.CDLL("libseccomp.so.2", use_errno=True)
    lib.seccomp_init.argtypes = [ctypes.c_uint32]
    lib.seccomp_init.restype = ctypes.c_void_p
    lib.seccomp_syscall_resolve_name.argtypes = [ctypes.c_char_p]
    lib.seccomp_syscall_resolve_name.restype = ctypes.c_int
    lib.seccomp_rule_add.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_int, ctypes.c_uint]
    lib.seccomp_rule_add.restype = ctypes.c_int
    lib.seccomp_export_bpf.argtypes = [ctypes.c_void_p, ctypes.c_int]
    lib.seccomp_export_bpf.restype = ctypes.c_int
    lib.seccomp_release.argtypes = [ctypes.c_void_p]
    ctx = lib.seccomp_init(0x00050000 | errno.EPERM)
    if not ctx:
        raise RuntimeError("Cannot create trusted worker filter")
    try:
        for name in SYSCALLS:
            n = lib.seccomp_syscall_resolve_name(name.encode())
            if n < 0 or lib.seccomp_rule_add(ctx, 0x7fff0000, n, 0) != 0:
                raise RuntimeError(f"Cannot allow required syscall {name}")
        with path.open("xb") as f:
            if lib.seccomp_export_bpf(ctx, f.fileno()) != 0:
                raise RuntimeError("Cannot export filter")
    finally:
        lib.seccomp_release(ctx)


def copy_tree(source, target):
    target.mkdir()
    for path in sorted(source.rglob("*")):
        dst = target / path.relative_to(source)
        if path.is_symlink():
            raise ValueError("Bundle resource symlink not supported")
        if path.is_dir():
            dst.mkdir()
        elif path.is_file():
            shutil.copyfile(path, dst)
        else:
            raise ValueError("Unexpected resource in worker bundle")


def bundle_files(root):
    root_stat=root.lstat()
    if not stat.S_ISDIR(root_stat.st_mode) or root_stat.st_mode & 0o022:
        raise ValueError("Worker root is not a private directory")
    entries = {}
    total = 0
    for p in sorted(root.rglob("*")):
        rel = p.relative_to(root).as_posix()
        st = p.lstat()
        if stat.S_ISDIR(st.st_mode):
            if st.st_mode & 0o022:
                raise ValueError("Worker directory is group/world writable")
            continue
        if not stat.S_ISREG(st.st_mode) or st.st_mode & 0o022 or st.st_nlink != 1:
            raise ValueError("Worker bundle contains an unqualified resource")
        if rel == "manifest.json":
            continue
        total += st.st_size
        if total > MAX_BUNDLE_BYTES or len(entries) >= MAX_FILES:
            raise ValueError("Worker package exceeds proof bounds")
        entries[rel] = {"size": st.st_size, "sha256": sha(p)}
    return entries


def package(runner, output):
    if platform.system() != "Linux" or platform.machine() != "x86_64":
        raise RuntimeError("Only Linux x86-64 worker qualification is supported")
    runner = runner.resolve(strict=True)
    output.mkdir(mode=0o700)  # caller must select a new, private build output
    (output / "bin").mkdir()
    (output / "lib").mkdir()
    shutil.copyfile(runner, output / "bin/ledger-run")
    (output / "bin/ledger-run").chmod(0o500)
    # Only for the operator-owned native build artifact, never caller data.
    ldd = subprocess.run(["/usr/bin/ldd", str(runner)], capture_output=True,
                         check=True, text=True, timeout=15).stdout
    loader = None
    for line in ldd.splitlines():
        bits = line.split()
        if not bits or bits[0] == "linux-vdso.so.1":
            continue
        if len(bits) >= 3 and bits[1] == "=>" and bits[2].startswith("/"):
            name, source = bits[0], Path(bits[2])
        elif bits[0].startswith("/lib64/ld-linux-x86-64.so.2"):
            source = Path(bits[0]); name = source.name; loader = name
        else:
            raise ValueError("Unresolved worker runtime dependency")
        if not re.fullmatch(r"[a-zA-Z0-9_.+-]+", name):
            raise ValueError("Invalid runtime dependency name")
        dst = output / "lib" / name
        if dst.exists():
            raise ValueError("Duplicate worker runtime dependency")
        shutil.copyfile(source, dst)
        dst.chmod(0o400)
    if loader != "ld-linux-x86-64.so.2":
        raise ValueError("Unsupported worker interpreter")
    (output / "lib" / loader).chmod(0o500)
    (output / "share/configurations").mkdir(parents=True)
    copy_tree(APP / "share/configurations" / PROFILE, output / "share/configurations" / PROFILE)
    copy_tree(APP / "share/stdplugs", output / "share/stdplugs")
    # Standard automation loads exactly these three native runtime modules.
    for rel in ("labels/label_sheet.lua", "product_card/product_card.lua",
                "fulfillment/pick_lists.lua"):
        dst = output / "share/addons" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(APP / "share/addons" / rel, dst)
    (output / "share/orion").mkdir()
    for name in ("themes", "lua"):
        copy_tree(APP.parents[1] / "build/share/orion" / name, output / "share/orion" / name)
    filter_bpf(output / "worker.bpf")
    # Freeze package content; real deployment requires operator/root-owned
    # read-only image. The QA process itself cannot change its readonly mount.
    for p in output.rglob("*"):
        if p.is_file() and not p.stat().st_mode & 0o100:
            p.chmod(0o400)
    manifest = {"format": 1, "profile": PROFILE, "machine": "x86_64",
                "bwrap": sha(BWRAP), "prlimit": sha(Path("/usr/bin/prlimit")), "launcher": sha(Path(__file__)), "files": bundle_files(output)}
    raw = canonical(manifest)
    (output / "manifest.json").write_bytes(raw)
    (output / "manifest.json").chmod(0o400)
    return hashlib.sha256(raw).hexdigest()


class Worker:
    def __init__(self, bundle, pin):
        self.bundle = Path(bundle).resolve(strict=True)
        if not re.fullmatch(r"[0-9a-f]{64}", pin):
            raise ValueError("Expected independently supplied worker manifest SHA256")
        self.pin = pin
        self.verify()

    def verify(self):
        manifest = self.bundle / "manifest.json"
        if (manifest.is_symlink() or not manifest.is_file() or manifest.stat().st_nlink != 1 or
            manifest.stat().st_mode & 0o022 or manifest.stat().st_size>MAX_BYTES):
            raise ValueError("Invalid worker manifest")
        raw = manifest.read_bytes()
        if len(raw) > MAX_BYTES or hashlib.sha256(raw).hexdigest() != self.pin:
            raise ValueError("Pinned worker manifest mismatch")
        parsed = json.loads(raw)
        if (set(parsed) != {"format", "profile", "machine", "bwrap", "prlimit", "launcher", "files"} or
            parsed["format"] != 1 or parsed["profile"] != PROFILE or
            parsed["machine"] != platform.machine() or platform.system() != "Linux" or
            sha(BWRAP) != parsed["bwrap"] or sha(Path("/usr/bin/prlimit")) != parsed["prlimit"] or
            sha(Path(__file__)) != parsed["launcher"] or parsed["files"] != bundle_files(self.bundle)):
            raise ValueError("Pinned worker contents/runtime mismatch")

    def execute(self, raw, intent, actor):
        self.verify()
        if len(raw) > MAX_BYTES:
            raise ValueError("Native input exceeds worker bound")
        if not re.fullmatch(r"appwrite:[a-zA-Z0-9._-]{1,36}", actor):
            raise ValueError("Invalid verified actor identity")
        # No script, path, executable, user-supplied configuration, or env.
        if intent["op"] not in {"post", "issue-original", "cancel-unpaid"}:
            raise ValueError("Unqualified worker intent")
        argv = ["/worker/bin/ledger-run", "--config", PROFILE,
                "--share", "/worker/share", "--data", "/work", "--write",
                "--trusted-intent", intent["op"], "--document-id", str(intent["document"]),
                "--verified-actor", actor, "--trusted-result"]
        if intent["op"] == "issue-original":
            argv += ["--form-id", "3"]
        elif intent["op"] == "cancel-unpaid":
            argv += ["--event-date", intent["event"], "--reason", intent["reason"]]
        return self._run(argv, raw)

    def _run(self, argv, raw=b""):
        # Native input/output are anonymous, bounded supervisor-owned FDs.
        # The worker can write only quota-limited private tmpfs; no host
        # directory, no retained second book, no user-mounted paths.
        with ((self.bundle / "worker.bpf").open("rb") as bpf,
              tempfile.TemporaryFile() as source, tempfile.TemporaryFile() as result):
            source.write(raw); source.seek(0)
            cmd = [str(BWRAP), "--unshare-user", "--unshare-pid", "--as-pid-1", "--unshare-ipc",
                   "--unshare-uts", "--disable-userns", "--die-with-parent",
                   "--new-session", "--cap-drop", "ALL", "--clearenv",
                   "--setenv", "LC_ALL", "C", "--setenv", "TZ", "UTC",
                   "--setenv", "LD_LIBRARY_PATH", "/worker/lib",
                   "--ro-bind", str(self.bundle), "/worker",
                   "--ro-bind", str(self.bundle / "lib/ld-linux-x86-64.so.2"),
                   "/lib64/ld-linux-x86-64.so.2",
                   "--size", "1048576", "--tmpfs", "/work",
                   "--perms", "0600", "--file", str(source.fileno()), "/work/infobase.xml",
                   "--dev", "/dev", "--remount-ro", "/dev", "--dir", "/share",
                   "--symlink", "/worker/share/orion", "/share/orion",
                   "--remount-ro", "/", "--chdir", "/work",
                   "--seccomp", str(bpf.fileno()), "--", *argv]
            # No preexec_fn (the caller may be multi-threaded). prlimit is a
            # fixed trusted host tool, never a command or option from a user.
            command = ["/usr/bin/prlimit", "--as=268435456", "--cpu=8",
                       "--fsize=131072", "--core=0", "--nofile=64", "--", *cmd]
            try:
                p = subprocess.run(command, env={"PATH": "/usr/bin"},
                     stdin=subprocess.DEVNULL, stdout=result, stderr=subprocess.DEVNULL,
                     pass_fds=(bpf.fileno(),source.fileno()), timeout=15, check=False)
            except (OSError, subprocess.TimeoutExpired) as e:
                raise ValueError("Sandbox unavailable or timed out") from e
            if p.returncode:
                raise ValueError("Sandbox rejected or trusted native engine failed")
            result.seek(0)
            output=result.read(MAX_BYTES+1)
            if not output or len(output)>MAX_BYTES:
                raise ValueError("Native result exceeds qualified bound")
            # No unsandboxed retry, fallback or persistent local book.
            return output



def repin_fixture(bundle):
    """Only for deliberately corrupt, independently pinned synthetic tests."""
    mf = bundle / "manifest.json"
    mf.chmod(0o600)
    manifest = json.loads(mf.read_bytes())
    manifest["files"] = bundle_files(bundle)
    raw = canonical(manifest)
    mf.write_bytes(raw)
    mf.chmod(0o400)
    return Worker(bundle, hashlib.sha256(raw).hexdigest())


def probe(worker, executable):
    """Independent synthetic adversarial witness, never mounted with real
    native worker. Same runtime manifest, namespace and seccomp policy.
    """
    with tempfile.TemporaryDirectory(prefix="ledger-sandbox-probe-") as top:
        folder = Path(top)
        sentinel = folder / "host-secret.txt"
        sentinel.write_bytes(b"synthetic-only, do not expose")
        bundle = folder / "bundle"
        shutil.copytree(worker.bundle, bundle)
        path = bundle / "bin/sandbox-probe"
        shutil.copyfile(executable, path)
        path.chmod(0o500)
        probe_worker = repin_fixture(bundle)
        # Probe must run under exactly the same sandbox policy, not mock OS.
        assert probe_worker._run(["/worker/bin/sandbox-probe", str(sentinel)]) == b"sandbox-ok"
        assert sentinel.read_bytes() == b"synthetic-only, do not expose"
        # A bundle mutated by host-side test tooling must fail pin checking.
        path.chmod(0o700)
        path.write_bytes(b"modified")
        try:
            probe_worker.verify()
        except ValueError:
            pass
        else:
            raise AssertionError("Tampered package passed the pin")
        try:
            Worker(worker.bundle, "0" * 64)
        except ValueError:
            pass
        else:
            raise AssertionError("Wrong manifest pin accepted")
    print("Independent sandbox witness: private PID/file scope, readonly package,"
          " host sentinel inaccessible, TCP/UNIX sockets and fork refused,"
          " no shell, CPU/size/memory and aggregate tmpfs quota enforced, tampered pin rejected.")


if __name__ == "__main__":
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--runner", type=Path, required=True)
    arg.add_argument("--output", type=Path, required=True)
    a = arg.parse_args()
    print(package(a.runner, a.output))
