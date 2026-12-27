#pragma once
#define FFX_GCC 1
#define FFX_CPU 1
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <algorithm>
#include <cmath>
#include <cassert>
#include <climits>
#include <cstdio>
template<size_t N> inline int wcscpy_s(wchar_t (&s)[N], const wchar_t* t){std::wcsncpy(s,t,N-1);s[N-1]=0;return 0;}
inline int wcscpy_s(wchar_t* s,size_t n,const wchar_t*t){std::wcsncpy(s,t,n-1);s[n-1]=0;return 0;}
inline int strcpy_s(char* s,size_t n,const char*t){std::strncpy(s,t,n-1);s[n-1]=0;return 0;}
template<size_t N,typename... T> inline int sprintf_s(char (&b)[N],const char* fmt,T...args){return std::snprintf(b,N,fmt,args...);}
template<typename... T> inline int sprintf_s(char*b,size_t n,const char* fmt,T...args){return std::snprintf(b,n,fmt,args...);}
#define _countof(a) (sizeof(a)/sizeof((a)[0]))
