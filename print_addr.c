#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "stddef.h"

int main(int argc, char* argv[])
{
    if(argc != 2)
    {
        printf(STDOUT_FILENO, "usage: %s [FILENAME]\n", argv[0]);
        exit();
    }

    int fd = open(argv[1], O_RDONLY);
    if(fd < 0)
    {
        printf(STDOUT_FILENO, "failed to open file '%s'.\n", argv[1]);
        exit();
    }

    if(printaddrs(fd) < 0)
    {
        printf(STDOUT_FILENO, "failed to print addrs.\n");
        exit();
    }

    exit();
}
