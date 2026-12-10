// Compile-only fixtures: none of these APIs is executed.
extern void *CreateFileA(const char *, ...);
extern void *CreateFileW(const unsigned short *, ...);
extern long NtCreateFile(void *, unsigned, void *, void *, void *, unsigned, unsigned, unsigned, unsigned, void *, unsigned);
extern long ZwCreateFile(void *, unsigned, void *, void *, void *, unsigned, unsigned, unsigned, unsigned, void *, unsigned);
enum { FILE_CREATE = 2, FILE_OPEN_IF = 3, FILE_OVERWRITE_IF = 5 };
void wh_open_file(int exclusive) {
    if (exclusive < 0) NtCreateFile(0, 0, 0, 0, 0, 0, 0, FILE_OVERWRITE_IF, 0, 0, 0);
    NtCreateFile(0, 0, 0, 0, 0, 0, 0, exclusive ? FILE_CREATE : FILE_OPEN_IF, 0, 0, 0);
}
void accepted_null(void) { CreateFileA("NUL", 0); }
void bad_direct(void) { CreateFileA("log", 0); }
void bad_variable_nul(const char *path) { CreateFileA(path, 0); }
void bad_native(void) { NtCreateFile(0, 0, 0, 0, 0, 0, 0, FILE_CREATE, 0, 0, 0); }
void bad_alias(void) { ZwCreateFile(0, 0, 0, 0, 0, 0, 0, FILE_OPEN_IF, 0, 0, 0); }
void bad_overwrite(void) { NtCreateFile(0, 0, 0, 0, 0, 0, 0, FILE_OVERWRITE_IF, 0, 0, 0); }
void unknown_disposition(unsigned disposition) { NtCreateFile(0, 0, 0, 0, 0, 0, 0, disposition, 0, 0, 0); }
