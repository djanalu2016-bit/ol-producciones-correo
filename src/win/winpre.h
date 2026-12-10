// Se incluye antes que cualquier otra cabecera en los archivos de Windows
// para que todo el programa use la version Unicode de la API.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
