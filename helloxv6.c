#include "types.h"
#include "stat.h"
#include "user.h"

#define TEST(expr)                              \
    do                                          \
    {                                           \
        int res = expr;                         \
        printf(1, #expr " returned %d\n", res); \
    } while(0)

int main(int argc, char* argv[])
{
    // test for n>0
    TEST(hello_number(5));
    // n<0
    TEST(hello_number(-7));
    exit();
}
