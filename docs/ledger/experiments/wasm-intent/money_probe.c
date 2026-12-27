#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include "money.h"
// Only diagnostic sink stubs: exact shared money.c arithmetic is unmodified.
int __wrap_fprintf(FILE *f,const char *format, ...){(void)f;(void)format;return 0;}
int __wrap_fflush(FILE *f){(void)f;return 0;}
_Static_assert(sizeof(int64_t)==8,"int64 width");
#ifndef __SIZEOF_INT128__
#error exact native widened multiplication unavailable
#endif
static int64_t result;
int test_mul(int64_t a,int64_t b,int64_t c){result=777;return money_mul_div(a,b,c,&result);}
int test_add(int64_t a,int64_t b){result=777;return money_add(a,b,&result);}
int64_t result_value(void){return result;}
