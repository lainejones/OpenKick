/* SPDX-License-Identifier: MPL-2.0 */
/* text.c - formatting of our own (libnix' has faults with %02X), messages, memory */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

char rm_err[600];

int vfmt(char *buf, int size, const char *f, va_list ap)
{
	int n = 0;
	char num[16];

	for (; *f; f++) {
		int left = 0, zero = 0, plus = 0, comma = 0, width = 0, len;
		const char *s;
		char sign = 0;

		if (*f != '%' || !*++f) {
			if (n < size - 1)
				buf[n] = *f;
			n++;
			if (!*f)
				break;
			continue;
		}
		for (;; f++) {
			if (*f == '-') left = 1;
			else if (*f == '0') zero = 1;
			else if (*f == '+') plus = 1;
			else if (*f == ',') comma = 1;
			else break;
		}
		while (*f >= '0' && *f <= '9')
			width = width * 10 + *f++ - '0';
		if (*f == 's') {
			s = va_arg(ap, const char *);
			len = strlen(s);
		} else if (*f == 'c') {
			num[0] = va_arg(ap, int);
			s = num;
			len = 1;
		} else if (*f == 'd' || *f == 'x' || *f == 'X') {
			U32 v = va_arg(ap, U32), base = *f == 'd' ? 10 : 16;
			char *p = num + sizeof(num);
			int digits = 0;

			if ((*f == 'd' || plus) && (int)v < 0) {
				v = -v;
				sign = '-';
			} else if (plus)
				sign = '+';
			do {
				if (comma && digits && digits % 3 == 0)
					*--p = ',';
				*--p = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % base];
				digits++;
			} while (v /= base);
			s = p;
			len = num + sizeof(num) - p;
		} else {
			num[0] = *f;
			s = num;
			len = 1;
		}
		width -= len + !!sign;
#define OUT(c) do { if (n < size - 1) buf[n] = (c); n++; } while (0)
		if (!left && !zero)
			while (width-- > 0) OUT(' ');
		if (sign)
			OUT(sign);
		if (!left && zero)
			while (width-- > 0) OUT('0');
		while (len--)
			OUT(*s++);
		if (left)
			while (width-- > 0) OUT(' ');
	}
	buf[n < size ? n : size - 1] = 0;
	return n < size ? n : size - 1;
}

int fmt(char *buf, int size, const char *f, ...)
{
	va_list ap;
	int n;

	va_start(ap, f);
	n = vfmt(buf, size, f, ap);
	va_end(ap);
	return n;
}

int fail(const char *f, ...)
{
	static char t[sizeof(rm_err)];                  /* the old message may be one of the arguments */
	va_list ap;

	va_start(ap, f);
	vfmt(t, sizeof(t), f, ap);
	va_end(ap);
	strcpy(rm_err, t);
	return 0;
}

void *get_mem(int n)
{
	void *p = malloc(n > 0 ? n : 1);

	if (!p)
		fail("not enough memory (%,d bytes)", n);
	return p;
}

char *copy_text(const char *s)
{
	char *p = get_mem(strlen(s) + 1);

	if (p)
		strcpy(p, s);
	return p;
}

int same_text(const char *a, const char *b)
{
	for (;; a++, b++) {
		int x = *a, y = *b;

		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y)
			return 0;
		if (!x)
			return 1;
	}
}

int path_root(const char *p)
{
#ifdef __amigaos__
	const char *c = strchr(p, ':');

	return c ? c - p + 1 : 0;
#else
	return *p == '/';
#endif
}

void path_drawer(const char *path, char *out)
{
	int n = path_file(path) - path;

	if (n > path_root(path))
		n--;                                    /* without the last / */
	if (n >= PATHLEN)
		n = PATHLEN - 1;
	memmove(out, path, n);
	out[n] = 0;
}

const char *path_file(const char *path)
{
	const char *f = path + path_root(path), *s = strrchr(f, '/');

	return s ? s + 1 : f;
}

void path_add(char *path, const char *name)
{
	int n = strlen(path);

	if (n > path_root(path) && path[n - 1] != '/' && n < PATHLEN - 1)
		path[n++] = '/';
	fmt(path + n, PATHLEN - n, "%s", name);
}
