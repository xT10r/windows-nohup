// winnohup_internal.h
#ifndef WINNOHUP_INTERNAL_H
#define WINNOHUP_INTERNAL_H

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdbool.h>

#ifndef WINNOHUP_VERSION
#define WINNOHUP_VERSION "dev"
#endif

// Проверка: является ли дескриптор консолью
int wh_is_console(HANDLE h);

// Сборка "сырой" командной строки из argv (без авто-кавычек)
char *wh_build_cmdline(int argc, char **argv);

// Сравнение базового имени exe и строки команды
int wh_same_basename(const char *path, const char *cmd);

// Маппинг ошибок CreateProcess в коды выхода nohup
int wh_map_start_error(DWORD err);

// Открытие nohup.out с fallback в %HOME%/%USERPROFILE%
HANDLE wh_open_nohup_file(SECURITY_ATTRIBUTES *sa);

#endif // WINNOHUP_INTERNAL_H
