#ifndef GET_DOCUMENTS_H
#define GET_DOCUMENTS_H

#define URL "https://intra.forge.epita.fr/"
#define SUBJECT "EMBEDDED_subject.html"
#define GIVEN_FILES "assets.tar.gz"

// Install Node.js, Playwright and Chromium when missing
int EnsureDependencies(void);
// Sign in on the forge with the browser
int Auth(void);
// Forget the saved session and sign in again
int Reauth(void);

// Save the forge page "url" as <data folder>/file_name
int DownloadPage(const char *url, const char *file_name);
int GetSubject(const char *repo_name);
// 0 : downloaded
int GetGivenFiles(const char *repo_name);
// Forge path of a git url (static buffer)
const char *GetLocalUrlRepo(const char *repo_name);

#endif /* GET_DOCUMENTS_H */
