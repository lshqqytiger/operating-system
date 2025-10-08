#include "types.h"
#include "user.h"
#include "stddef.h"

char* optarg = NULL;
int optind   = 0;
int opterr   = 0;
int optopt   = 0;

int getopt(int argc, char* const* argv, const char* opts)
{
    if(optind >= argc)
    {
        return -1;
    }
    if(argv[optind][0] != '-' || !isalpha(argv[optind][1]) || argv[optind][2] != '\0')
    {
        opterr = 1;
        return -1;
    }

    char result = argv[optind++][1];
    char* pos   = strchr(opts, result);
    if(pos == NULL)
    {
        optopt = result;
        return '?';
    }

    if(*++pos == ':')
    {
        optarg = argv[optind++];
    }
    else
    {
        optarg = NULL;
    }

    return result;
}

void clearopt()
{
    optarg = NULL;
    optind = 0;
    opterr = 0;
    optopt = 0;
}
