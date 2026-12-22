#ifndef INTERRUPT_H
#define INTERRUPT_H

// Like system() but Ctrl+C is never swallowed
int JarvisSystem(const char *command);

// Every system() of Jarvis goes through JarvisSystem
#define system JarvisSystem

#endif /* ! INTERRUPT_H */
