#ifndef INSTALL_HANDLER_H
#define INSTALL_HANDLER_H

// Install "package" (logical name of platform.sh) unless "binary" exists.
// Returns 0 when the binary is available.
int InstallPackage(const char *package, const char *binary);

#endif /* INSTALL_HANDLER_H */
