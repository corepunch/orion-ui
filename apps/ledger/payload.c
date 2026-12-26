// Shared strict, fixed-row base64 used by retained binary evidence.
#include "ledger.h"

static int b64_digit(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

bool ledger_blob_decode(const char *s, size_t n, unsigned char *data, size_t capacity, size_t *bytes) {
  if (n % 4) return false;
  *bytes = 0;
  for (size_t i = 0; i < n; i += 4) {
    int a = b64_digit(s[i]), b = b64_digit(s[i + 1]);
    int c = s[i + 2] == '=' ? -2 : b64_digit(s[i + 2]);
    int d = s[i + 3] == '=' ? -2 : b64_digit(s[i + 3]);
    if (a < 0 || b < 0 || c == -1 || d == -1 || (c == -2 && d != -2) ||
        ((c == -2 || d == -2) && i + 4 != n) ||
        (c == -2 && (b & 15)) || (d == -2 && c >= 0 && (c & 3))) return false;
    size_t count = 1 + (c >= 0) + (d >= 0);
    if (count > capacity - *bytes) return false;
    data[(*bytes)++] = (unsigned char)((a << 2) | (b >> 4));
    if (c >= 0) data[(*bytes)++] = (unsigned char)((b << 4) | (c >> 2));
    if (d >= 0) data[(*bytes)++] = (unsigned char)((c << 6) | d);
  }
  return true;
}


void ledger_blob_encode(const unsigned char *data, size_t length, char out[LEDGER_BLOB_CHARS + 1]) {
  static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t n = 0;
  for (size_t i = 0; i < length; i += 3) {
    unsigned b = i+1<length ? data[i+1] : 0, c = i+2<length ? data[i+2] : 0;
    out[n++] = alphabet[data[i] >> 2];
    out[n++] = alphabet[(data[i] & 3) * 16 + (b >> 4)];
    out[n++] = i+1<length ? alphabet[(b & 15) * 4 + (c >> 6)] : '=';
    out[n++] = i+2<length ? alphabet[c & 63] : '=';
  }
  out[n] = 0;
}

// SHA-256 of exact retained bytes, independent of platform and UI language.
static uint32_t ed_rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void ledger_sha256(const unsigned char *data, size_t len, char hex[65]) {
  static const uint32_t k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
  };
  uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  size_t blocks = len / 64 + (len % 64 < 56 ? 1 : 2);
  for (size_t block = 0; block < blocks; block++) {
    unsigned char bytes[64] = {0};
    for (size_t j = 0; j < 64; j++) {
      size_t i = block * 64 + j;
      if (i < len) bytes[j] = data[i];
      else if (i == len) bytes[j] = 0x80;
    }
    if (block == blocks - 1)
      for (int j = 0; j < 8; j++) bytes[63 - j] = (unsigned char)(((uint64_t)len * 8) >> (j * 8));
    uint32_t w[64];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)bytes[i*4]<<24 | (uint32_t)bytes[i*4+1]<<16 | (uint32_t)bytes[i*4+2]<<8 | bytes[i*4+3];
    for (int i = 16; i < 64; i++) {
      uint32_t x = w[i-15], y = w[i-2];
      w[i] = w[i-16] + (ed_rotr(x,7)^ed_rotr(x,18)^(x>>3)) + w[i-7] + (ed_rotr(y,17)^ed_rotr(y,19)^(y>>10));
    }
    uint32_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], z=h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t t1 = z + (ed_rotr(e,6)^ed_rotr(e,11)^ed_rotr(e,25)) + ((e&f)^(~e&g)) + k[i] + w[i];
      uint32_t t2 = (ed_rotr(a,2)^ed_rotr(a,13)^ed_rotr(a,22)) + ((a&b)^(a&c)^(b&c));
      z=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=z;
  }
  for (int i = 0; i < 8; i++) snprintf(hex + i*8, 9, "%08x", (unsigned)h[i]);
}

void ledger_copy_text(char *dst, size_t sz, const char *src) {
  size_t n = strlen(src);
  if (n >= sz) {
    n = sz - 1;
    while (n && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}
