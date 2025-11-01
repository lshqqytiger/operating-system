#include "types.h"
#include "user.h"
#include "stddef.h"

int main(void)
{
    printf(STDOUT_FILENO, "created a snapshot #%d.\n", snapshot_create());

    exit();
}
