#include "types.h"
#include "stat.h"
#include "user.h"

int main(int argc, char* argv[])
{
    // memstress (pid=4)
    sleep(100);

    // memstress (pid=5)
    sleep(100);

    // memdump (pid=6)
    sleep(100);

    // memdump (pid=7)
    sleep(100);

    for(int i = 0; i < 4; ++i)
    {
        wait();
    }

    // memdump (pid=8)
    wait();

    exit();
}
