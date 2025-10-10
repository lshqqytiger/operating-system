#include "types.h"
#include "stat.h"
#include "user.h"
#include "stdbool.h"

static void putc(int fd, char c) { write(fd, &c, 1); }

static void printint(int fd, int xx, int base, int pad, bool ext)
{
    static char digits[] = "0123456789ABCDEF";
    char buf[16];
    int i;
    bool neg;
    uint x;

    neg = false;
    if(base == 10 && ext && xx < 0)
    {
        neg = true;
        x   = -xx;
    }
    else
    {
        x = xx;
    }

    i = 0;
    do
    {
        buf[i++] = digits[x % base];
    } while((x /= base) != 0);

    pad -= i;
    while(--pad >= 0)
    {
        buf[i++] = '0';
    }

    if(neg)
    {
        buf[i++] = '-';
    }
    if(base == 16 && ext)
    {
        buf[i++] = 'x';
        buf[i++] = '0';
    }

    while(--i >= 0)
    {
        putc(fd, buf[i]);
    }
}

// Print to the given fd. Only understands %d, %x, %p, %s.
void printf(int fd, const char* fmt, ...)
{
    char* s;
    int c, i, state;
    bool pfx;
    int pad;
    uint* ap;

    state = 0;
    ap    = (uint*)(void*)&fmt + 1;
    for(i = 0; fmt[i]; i++)
    {
        c = fmt[i] & 0xff;
        if(state == 0)
        {
            if(c == '%')
            {
                state = '%';
                pfx   = false;
                pad   = 0;
            }
            else
            {
                putc(fd, c);
            }
        }
        else if(state == '%')
        {
            if(c == 'd')
            {
                printint(fd, *ap, 10, pad, true);
                ap++;
            }
            else if(c == 'x')
            {
                printint(fd, *ap, 16, pad, pfx);
                ap++;
            }
            else if(c == 'p')
            {
                printint(fd, *ap, 16, 8, true);
                ap++;
            }
            else if(c == 's')
            {
                s = (char*)*ap;
                ap++;
                if(s == 0)
                    s = "(null)";
                while(*s != 0)
                {
                    putc(fd, *s);
                    s++;
                }
            }
            else if(c == 'c')
            {
                putc(fd, *ap);
                ap++;
            }
            else if(c == '%')
            {
                putc(fd, c);
            }
            else if(c == '#')
            {
                pfx = true;
                continue;
            }
            else if(isdigit(c))
            {
                pad = c - '0';
                continue;
            }
            else
            {
                // Unknown % sequence.  Print it to draw attention.
                putc(fd, '%');
                putc(fd, c);
            }
            state = 0;
        }
    }
}
