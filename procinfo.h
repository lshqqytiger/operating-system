#include "defs.h"

struct procinfo
{
    int pid;       // 대상 pid
    int ppid;      // 부모 pid
    int state;     // enum procstate 값
    uint sz;       // 메모리 크기(바이트)
    char name[16]; // 프로세스 이름
};
