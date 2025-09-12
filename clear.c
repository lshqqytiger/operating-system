#include "types.h"
#include "stat.h"
#include "user.h"

int main(void)
{
    printf(STDOUT_FILENO, "\e[1;1H\e[2J");
    exit();
}
