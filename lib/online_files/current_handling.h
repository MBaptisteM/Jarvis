#pragma once

// 1 for "current" and its short forms
int IsCurrentKeyword(const char *argument);
// Ask which current project to clone, malloc'd git url
char *GetCurrentRepo(void);
