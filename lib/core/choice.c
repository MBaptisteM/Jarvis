#include "choice.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>

#include "ui.h"

#define CHOICE_TICK_MS 100 // how often the state of the terminal is checked
#define CHOICE_ESC_MS 50 // wait for the rest of an arrow key (ESC [ A)

// State wanted while a question is displayed (raw mode)
static struct termios choice_raw;
static int choice_raw_valid = 0;

// Terminal before raw mode, put back by the signal handler
static struct termios choice_saved;
static const int CHOICE_SIGNALS[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
#define CHOICE_SIGNAL_COUNT 4
static struct sigaction choice_old_actions[CHOICE_SIGNAL_COUNT];

// Terminal width at last draw, 0 if unknown
static int choice_columns = 0;

// Returned by __ReadByte when the window was resized
#define CHOICE_RESIZED 2

// 1 if terminal width changed since last call
static int __WindowResized(void)
{
    int now = UiTerminalColumns(stdout);
    if (now == choice_columns)
        return 0;

    choice_columns = now;
    return 1;
}

// Restore raw mode if another process reset it
static void __KeepRawMode(void)
{
    struct termios now;
    if (!choice_raw_valid || tcgetattr(STDIN_FILENO, &now) != 0)
        return;

    if ((now.c_lflag & (ECHO | ICANON)) != 0)
        tcsetattr(STDIN_FILENO, TCSANOW, &choice_raw);
}

// 1 : byte | 0 : timeout | -1 : end | CHOICE_RESIZED
static int __ReadByte(unsigned char *c, int timeout_ms)
{
    int waited = 0;
    while (1)
    {
        __KeepRawMode();
        if (timeout_ms < 0 && __WindowResized())
            return CHOICE_RESIZED;

        int tick = CHOICE_TICK_MS;
        if (timeout_ms >= 0 && timeout_ms - waited < tick)
            tick = timeout_ms - waited;

        struct pollfd pfd = { STDIN_FILENO, POLLIN, 0 };
        int ready = poll(&pfd, 1, tick);
        if (ready < 0)
        {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (ready > 0)
        {
            ssize_t count = read(STDIN_FILENO, c, 1);
            if (count == 1)
                return 1;
            if (count < 0 && errno == EINTR)
                continue;
            return -1;
        }

        waited += tick;
        if (timeout_ms >= 0 && waited >= timeout_ms)
            return 0;
    }
}

// Empty option : blank separator, not selectable
static int __Selectable(const char *options[], int index)
{
    return options[index][0] != '\0';
}

// Next selectable option, looping
static int __NextSelectable(const char *options[], int num_choices, int from,
                            int step)
{
    int index = from;
    for (int k = 0; k < num_choices; k++)
    {
        index = (index + step + num_choices) % num_choices;
        if (__Selectable(options, index))
            return index;
    }
    return from;
}

// One row per option, cut with ellipsis
static void __PrintOption(const char *text)
{
    size_t length = strlen(text);
    int cut = 0;

    if (choice_columns > 0)
    {
        int room = choice_columns > 11 ? choice_columns - 3 : 8;
        size_t fit = UiFitBytes(text, room);
        cut = fit < length;
        length = cut ? UiFitBytes(text, room - 1) : length;
    }

    printf("%.*s%s", (int)length, text, cut ? "\xE2\x80\xA6" : "");
}

static void __DrawMenu(const char *options[], int num_choices, int choice)
{
    for (int i = 0; i < num_choices; i++)
    {
        if (!__Selectable(options, i))
        {
            printf("\n");
            continue;
        }

        printf(i == choice ? "> \033[7m" : "  ");
        __PrintOption(options[i]);
        printf(i == choice ? "\033[0m\n" : "\n");
    }
    fflush(stdout);
}

// Back to the first row of the menu, and clear everything under it
static void __EraseMenu(int num_choices)
{
    if (num_choices > 0)
        printf("\033[%dA", num_choices);
    printf("\033[J");
    fflush(stdout);
}

// Ctrl+C in raw mode : restore the terminal, then die as usual
static void __OnSignal(int signal_number)
{
    tcsetattr(STDIN_FILENO, TCSANOW, &choice_saved);
    const char reset[] = "\033[0m\n";
    if (write(STDOUT_FILENO, reset, sizeof(reset) - 1) < 0)
        _exit(128 + signal_number);
    signal(signal_number, SIG_DFL);
    raise(signal_number);
}

static void __HandleSignals(void)
{
    struct sigaction action = { .sa_handler = __OnSignal };
    sigemptyset(&action.sa_mask);
    for (int i = 0; i < CHOICE_SIGNAL_COUNT; i++)
        sigaction(CHOICE_SIGNALS[i], &action, &choice_old_actions[i]);
}

static void __RestoreSignals(void)
{
    for (int i = 0; i < CHOICE_SIGNAL_COUNT; i++)
        sigaction(CHOICE_SIGNALS[i], &choice_old_actions[i], NULL);
}

static void __EnableRawMode(struct termios *orig);

static void __DisableRawMode(struct termios *orig);

// Arrow menu : chosen index, -1 if input closed
int ChoiceMCQ(const char *options[], int num_choices)
{
    if (!isatty(STDIN_FILENO))
        return -1;

    struct termios orig;
    __EnableRawMode(&orig);
    choice_columns = UiTerminalColumns(stdout);

    int choice = 0;
    int closed = 0;
    if (num_choices > 0 && !__Selectable(options, 0))
        choice = __NextSelectable(options, num_choices, 0, 1);

    while (1)
    {
        __DrawMenu(options, num_choices, choice);

        unsigned char c;
        int key = __ReadByte(&c, -1);
        if (key == CHOICE_RESIZED)
        {
            __EraseMenu(num_choices); // drawn again at the new width
            continue;
        }
        if (key <= 0)
        {
            closed = 1;
            break;
        }

        if (c == 27)
        {
            unsigned char start;
            unsigned char dir;
            if (__ReadByte(&start, CHOICE_ESC_MS) == 1
                && (start == '[' || start == 'O')
                && __ReadByte(&dir, CHOICE_ESC_MS) == 1)
            {
                if (dir == 'A')
                    choice = __NextSelectable(options, num_choices, choice, -1);
                if (dir == 'B')
                    choice = __NextSelectable(options, num_choices, choice, 1);
            }
        }
        else if (c == '\n' || c == '\r')
        {
            break;
        }

        __EraseMenu(num_choices);
    }

    __EraseMenu(num_choices);
    __DisableRawMode(&orig);
    return closed ? -1 : choice;
}

static void __EnableRawMode(struct termios *orig)
{
    struct termios raw;
    tcgetattr(STDIN_FILENO, orig);
    choice_saved = *orig;
    __HandleSignals();
    raw = *orig;
    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    choice_raw = raw;
    choice_raw_valid = 1;
}

static void __DisableRawMode(struct termios *orig)
{
    choice_raw_valid = 0;
    __RestoreSignals();
    tcsetattr(STDIN_FILENO, TCSAFLUSH, orig);
    if (system("stty sane") == -1)
        errx(EXIT_FAILURE, "ERROR Impossible to reset the terminal");
}
