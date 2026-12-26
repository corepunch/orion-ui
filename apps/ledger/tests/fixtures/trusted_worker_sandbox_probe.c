// Benign independent synthetic sandbox witness. Not included in the worker.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

static int denied_open(const char *path, int flags) {
  int fd = open(path, flags);
  if (fd >= 0) { close(fd); return 0; }
  return errno == ENOENT || errno == EACCES || errno == EPERM || errno == EROFS;
}

int main(int argc, char **argv) {
  if (argc != 2 || getpid() != 1 || getenv("APPWRITE_API_KEY") || getenv("SYNTHETIC_SECRET"))
    return 1;
  for(int fd=3;fd<64;fd++) if(fcntl(fd,F_GETFD)!=-1 || errno!=EBADF)return 18;
  if (!denied_open(argv[1], O_RDONLY) || !denied_open(argv[1], O_WRONLY) ||
      !denied_open("/worker/manifest.json", O_WRONLY) ||
      !denied_open("/proc/self/mem", O_RDONLY)) return 2;
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock >= 0) { close(sock); return 3; }
  if (errno != EPERM) return 4;
  sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock >= 0) { close(sock); return 5; }
  if (errno != EPERM || fork() != -1 || errno != EPERM) return 6;
  char *args[] = {"/bin/sh", "-c", "exit 1", NULL};
  execv(args[0], args);  // no external executable in sealed image
  if (errno != ENOENT && errno != EACCES && errno != EPERM) return 7;
  struct rlimit limits;
  if (getrlimit(RLIMIT_AS, &limits) || limits.rlim_max != 268435456 ||
      getrlimit(RLIMIT_FSIZE, &limits) || limits.rlim_max != 131072 ||
      getrlimit(RLIMIT_CPU, &limits) || limits.rlim_max != 8) return 8;
  void *over = mmap(NULL, 536870912, PROT_READ|PROT_WRITE, MAP_ANONYMOUS|MAP_PRIVATE, -1, 0);
  if (over != MAP_FAILED) { munmap(over, 536870912); return 9; }
  if (errno != ENOMEM) return 10;
  int fd = open("/work/probe.txt", O_WRONLY|O_CREAT|O_EXCL, 0600);
  if (fd < 0 || write(fd, "sandbox-ok", 10) != 10) return 11;
  if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || pwrite(fd, "x", 1, 131072) != -1 || errno != EFBIG)
    return 12;
  if (close(fd)) return 13;
  // Quota on the private tmpfs applies across files, not only individual fd.
  unsigned char payload[4096]={0};
  int exhausted=0;
  for(int i=0;i<16&&!exhausted;i++){
    char name[]="/work/f0";
    name[7]=(char)('a'+i);
    fd=open(name,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0) { if(errno!=ENOSPC)return 14; exhausted=1; break; }
    for(int j=0;j<32;j++){
      if(write(fd,payload,sizeof(payload))!=(ssize_t)sizeof(payload)){
        if(errno!=ENOSPC)return 15;
        exhausted=1; break;
      }
    }
    close(fd);
  }
  if(!exhausted)return 16;
  return write(STDOUT_FILENO,"sandbox-ok",10)==10?0:17;
}
