// Isolated prototype: libc syscall symbols are resolved inside linear memory.
// No host WASI context, no real file, environment, clock, random or fd capability.
#include <stdint.h>
#include <string.h>
#define ERR 8
#define D1(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a){(void)a;return ERR;}
#define D2(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a,int32_t b){(void)a;(void)b;return ERR;}
#define D3(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a,int32_t b,int32_t c){(void)a;(void)b;(void)c;return ERR;}
#define D4(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a,int32_t b,int32_t c,int32_t d){(void)a;(void)b;(void)c;(void)d;return ERR;}
#define D5(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a,int32_t b,int32_t c,int32_t d,int32_t e){(void)a;(void)b;(void)c;(void)d;(void)e;return ERR;}
#define D6(n) int32_t __imported_wasi_snapshot_preview1_##n(int32_t a,int32_t b,int32_t c,int32_t d,int32_t e,int32_t f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return ERR;}
D1(fd_close) D2(fd_fdstat_set_flags) D2(fd_renumber) D2(fd_fdstat_get) D2(fd_filestat_get) D2(fd_prestat_get) D3(fd_prestat_dir_name) D4(fd_read) D4(fd_write) D5(path_filestat_get) D6(path_readlink) D3(path_unlink_file) D4(poll_oneoff)
int32_t __imported_wasi_snapshot_preview1_fd_seek(int32_t a,int64_t b,int32_t c,int32_t d){(void)a;(void)b;(void)c;(void)d;return ERR;}
int32_t __imported_wasi_snapshot_preview1_path_open(int32_t a,int32_t b,int32_t c,int32_t d,int32_t e,int64_t f,int64_t g,int32_t h,int32_t i){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i;return ERR;}
int32_t __imported_wasi_snapshot_preview1_environ_sizes_get(uint32_t a,uint32_t b){*(uint32_t*)(uintptr_t)a=0;*(uint32_t*)(uintptr_t)b=0;return 0;}
int32_t __imported_wasi_snapshot_preview1_environ_get(int32_t a,int32_t b){(void)a;(void)b;return 0;}
int32_t __imported_wasi_snapshot_preview1_clock_time_get(int32_t a,int64_t b,int32_t c){(void)a;(void)b;(void)c;return ERR;}
// libxml2 2.15.x aborts when its internal dictionary hash seed is absent.
// This fixed deterministic guest-local sequence is for parser hash layout only,
// never for authentication, tokens, IDs, crypto, or any secret. Fuel/memory
// bound malformed inputs and each request gets a fresh instance.
int32_t __imported_wasi_snapshot_preview1_random_get(uint32_t p,uint32_t n){
 if(n>4096)return ERR;uint64_t x=UINT64_C(0x9e3779b97f4a7c15);
#ifdef LEDGER_FULL_HEADLESS
 extern uint64_t headless_seed;x=headless_seed?headless_seed:x;
#endif
 unsigned char *b=(unsigned char*)(uintptr_t)p;
 for(uint32_t i=0;i<n;i++){x^=x<<13;x^=x>>7;x^=x<<17;b[i]=(unsigned char)x;}return 0;
}
__attribute__((noreturn)) void __imported_wasi_snapshot_preview1_proc_exit(int32_t a){(void)a;__builtin_trap();}
