#include <stdlib.h>

#include "get_documents.h"
#include "root_repo.h"
#include "ui.h"

// Sign in to the forge, then make sure the root repository exists
int main(void)
{
    int result = Auth();

    if (result != EXIT_SUCCESS)
        return result;

    char *root = RootEnsure();
    if (root == NULL)
        return EXIT_FAILURE;

    UiInfo("Root repository:\n%s", root);
    free(root);
    return EXIT_SUCCESS;
}
