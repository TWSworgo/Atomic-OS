#ifndef ATOM_STRING_H
#define ATOM_STRING_H

#include "types.h"

void*  ak_memcpy(void* dst, const void* src, size_t n);
void*  ak_memset(void* dst, int val, size_t n);
void*  ak_memmove(void* dst, const void* src, size_t n);
int    ak_memcmp(const void* a, const void* b, size_t n);

size_t ak_strlen(const char* s);
int    ak_strcmp(const char* a, const char* b);
int    ak_stricmp(const char* a, const char* b);
int    ak_strncmp(const char* a, const char* b, size_t n);
char*  ak_strcpy(char* dst, const char* src);
char*  ak_strncpy(char* dst, const char* src, size_t n);
char*  ak_strcat(char* dst, const char* src);
char*  ak_strchr(const char* s, int c);
bool   ak_strcontains_ci(const char* hay, const char* needle);

void   ak_itoa(int64_t val, char* buf, int base);
void   ak_utoa(uint64_t val, char* buf, int base);
int64_t ak_atoi(const char* s);
int    ak_snprintf(char* buf, size_t size, const char* fmt, ...);

#endif
