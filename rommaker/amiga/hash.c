/* SPDX-License-Identifier: MPL-2.0 */
/* hash.c - SHA-256 (FIPS 180-4) and the CRC-32 that zip and EPROM programmers use */
#include <string.h>
#include "rm.h"

static const U32 K[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
	0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
	0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
	0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

#define R(x, n) ((x) >> (n) | (x) << (32 - (n)))

static void block(struct Sha *s, const U8 *p)
{
	static U32 w[64];
	U32 a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7], t, u;
	int i;

	for (i = 0; i < 16; i++, p += 4)
		w[i] = be32(p);
	for (; i < 64; i++) {
		t = w[i - 15];
		u = w[i - 2];
		w[i] = w[i - 16] + w[i - 7] + (R(t, 7) ^ R(t, 18) ^ t >> 3) + (R(u, 17) ^ R(u, 19) ^ u >> 10);
	}
	for (i = 0; i < 64; i++) {
		t = h + (R(e, 6) ^ R(e, 11) ^ R(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
		u = (R(a, 2) ^ R(a, 13) ^ R(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
		h = g; g = f; f = e; e = d + t; d = c; c = b; b = a; a = t + u;
	}
	s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

void sha_start(struct Sha *s)
{
	static const U32 first[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

	memcpy(s->h, first, sizeof(first));
	s->n = 0;
}

void sha_add(struct Sha *s, const U8 *p, int n)
{
	int have = s->n & 63;

	s->n += n;
	if (have) {
		int k = 64 - have < n ? 64 - have : n;

		memcpy(s->b + have, p, k);
		p += k;
		n -= k;
		if (have + k < 64)
			return;
		block(s, s->b);
	}
	for (; n >= 64; p += 64, n -= 64)
		block(s, p);
	memcpy(s->b, p, n);
}

void sha_end(struct Sha *s, U8 *out)
{
	U32 bits = s->n << 3, high = s->n >> 29;
	int have = s->n & 63, i;

	s->b[have++] = 0x80;
	if (have > 56) {
		memset(s->b + have, 0, 64 - have);
		block(s, s->b);
		have = 0;
	}
	memset(s->b + have, 0, 56 - have);
	put32(s->b + 56, high);
	put32(s->b + 60, bits);
	block(s, s->b);
	for (i = 0; i < 8; i++)
		put32(out + 4 * i, s->h[i]);
}

void sha_text(const U8 *h, char *out)
{
	int i;

	for (i = 0; i < 32; i++)
		fmt(out + 2 * i, 3, "%02x", h[i]);
}

U32 crc32_add(U32 crc, const U8 *p, int n)
{
	static U32 table[256];

	if (!table[1]) {
		U32 i, k, c;

		for (i = 0; i < 256; i++) {
			for (c = i, k = 0; k < 8; k++)
				c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1;
			table[i] = c;
		}
	}
	crc = ~crc;
	while (n--)
		crc = table[(crc ^ *p++) & 0xFF] ^ crc >> 8;
	return ~crc;
}
