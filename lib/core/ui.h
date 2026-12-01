#ifndef UI_H
#define UI_H

#include <err.h>
#include <stddef.h>
#include <stdio.h>

// Boxed panels, one color per kind

typedef enum
{
    UI_INFO,
    UI_SUCCESS,
    UI_WARNING,
    UI_ERROR
} UiKind;

// Generic panel. title == NULL -> default title of the kind.
void UiPanel(FILE *stream, UiKind kind, const char *title, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

// Same, with the text in bold green
void UiPanelBold(FILE *stream, UiKind kind, const char *title, const char *fmt,
                 ...) __attribute__((format(printf, 4, 5)));

// On stdout
void UiInfo(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void UiSuccess(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void UiQuestion(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// On stderr
void UiWarning(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void UiError(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Bold markers inside panel text, take no room
#define UI_BOLD "\001"
#define UI_NORMAL "\002"

// Terminal columns, 0 if unknown
int UiTerminalColumns(FILE *stream);

// Bytes fitting in columns, no cut character
size_t UiFitBytes(const char *text, int columns);

// Replacements of errx / err : red panel on stderr, then exit(status)
void UiErrx(int status, const char *fmt, ...)
    __attribute__((noreturn, format(printf, 2, 3)));
void UiErr(int status, const char *fmt, ...)
    __attribute__((noreturn, format(printf, 2, 3)));

// errx / err replaced by red panels
#undef err
#undef errx
#define err(status, ...) UiErr((status), __VA_ARGS__)
#define errx(status, ...) UiErrx((status), __VA_ARGS__)

#endif /* UI_H */
