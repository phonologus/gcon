/*
 * sha256.h: SHA-256 (FIPS 180-4). Plain C11 and libc, nothing of gcon's:
 * sha256.h and sha256.c may be copied into other programs.
 */
#ifndef SHA256_H
#define SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
	uint32_t h[8];
	uint64_t len;           /* bytes hashed so far */
	unsigned char buf[64];  /* a partial block */
	size_t nbuf;
} SHA256;

void sha256_init(SHA256 *c);
void sha256_update(SHA256 *c, const void *p, size_t n);
void sha256_final(SHA256 *c, unsigned char digest[32]);

/* sha256_hex writes the digest of p[0:n] as 64 lower-case hex digits
 * and a NUL into hex. */
void sha256_hex(const void *p, size_t n, char hex[65]);

#endif
