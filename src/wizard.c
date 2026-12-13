#include "wizard.h"

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <termios.h>
#include <string.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t painter;
static enum { WORK, REMOVE, INSERT, ANSWER } stage;
static bool enabled, quit, active;
static char speech[160];

static void line(int row, int width, const char *s, int length) {
    if (length < 0) length = (int)strlen(s);
    printf("\033[%d;%dH%s", row, width > length ? (width-length)/2+1 : 1, s);
}

static void draw(unsigned tick) {
    struct winsize size = {0};
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
    int w = size.ws_col ?: 80, h = size.ws_row ?: 24;
    bool blink = tick%43 == 31 || tick%43 == 32 || tick%43 == 37;
    bool light = stage == WORK ? (!enabled && (tick/4)%2) : enabled;
    bool color = !getenv("NO_COLOR");
    const char *blue = color ? "\033[38;5;117m" : "";
    const char *pink = color ? "\033[38;5;211m" : "";
    const char *plain = "\033[0m";
    const char *face[] = {
        "       .~^~^~.       ",
        "    .~'   ~   '~.    ",
        " .-:             :-. ",
        " /  .---.   .---.  \\ ",
        blink ? "=| (  -  )=(  -  ) |=" :
                "=| (  o  )=(  o  ) |= ",
        "(   '---'   '---'   )",
        " '~.     (@)     .~' ",
        "    '~..  w  ..~'    ",
        "      \\ '---' /      ",
        "     ( )\\ v /( )     ",
        "     (_/ '-' \\_)     "
    };
    const char *box[] = {
        "", "", " .-----------.  ", "/___________/|  ",
        "|           ||  ", "|  RTL9201  ||  ", "|           ||  ",
        "|           ||  ", "|___________|/  ",
        stage == INSERT ? "         .--[=  " : "      |         ",
        stage == INSERT ? "         '----  " : "      '-----[=  "
    };
    const char *text = speech;
    if (w < 20 || h < 6) {
        printf("\033[0m\033[2J");
        line(1,w,"resize",6);
        fflush(stdout);
        return;
    }
    bool wide = w >= 46 && h >= 17;
    int rows = wide ? 16 : (h >= 7 ? 6 : 4);
    int top = h > rows ? (h-rows)/2+1 : 1;
    printf("\033[0m\033[2J");
    if (wide) {
        for (int i=0; i<11; ++i) {
            printf("\033[%d;%dH%s%s%s", top+i, (w-43)/2+1,
                   i==3 || i==4 || i==5 ? blue : i==9 ? pink : "", face[i], plain);
            if (i == 7)
                printf("\033[%dG| %s%s%s         ||", (w-43)/2+28,
                       light ? blue : "", light ? "*" : ".", plain);
            else printf("\033[%dG%s", (w-43)/2+28,box[i]);
        }
        top += 11;
    } else if (h >= 7) {
        char compact[64];
        snprintf(compact,sizeof(compact),"%s  [%c]",blink?"( - )=( - )":"( o )=( o )",light?'*':'.');
        line(top++,w,compact,-1);
    }
    if (h >= 7) {
        line(top++,w,"очкаscii",8);
        ++top;
    }
    printf("\033[1m");
    int limit = w > 6 ? w-4 : 1;
    while (*text && top <= h) {
        int n=(int)strlen(text);
        if (n>limit) {
            n=limit;
            while (n && text[n]!=' ') --n;
            if (!n) n=limit;
        }
        char part[sizeof(speech)];
        memcpy(part,text,(size_t)n);
        part[n]=0;
        line(top++,w,part,n);
        text+=n;
        while (*text==' ') text++;
    }
    printf("%s",plain);
    if (stage == ANSWER && top <= h)
        line(top,w,"[y] yes    [n] no",-1);
    fflush(stdout);
}

static void *paint(void *unused) {
    (void)unused;
    unsigned tick=0;
    for (;;) {
        pthread_mutex_lock(&lock);
        if (quit) { pthread_mutex_unlock(&lock); break; }
        draw(tick++);
        pthread_mutex_unlock(&lock);
        usleep(100000);
    }
    return NULL;
}

void screen_start(bool on) {
    enabled=on;
    if (!isatty(STDOUT_FILENO) || !isatty(STDIN_FILENO)) return;
    setvbuf(stdout,NULL,_IOFBF,16384);
    printf("\033[?1049h\033[?25l");
    strcpy(speech,"I'm looking for your case");
    active=pthread_create(&painter,NULL,paint,NULL)==0;
    if (!active) { printf("\033[?25h\033[?1049l"); fflush(stdout); }
}

void screen_stop(void) {
    if (!active) return;
    pthread_mutex_lock(&lock);
    quit=true;
    pthread_mutex_unlock(&lock);
    pthread_join(painter,NULL);
    printf("\033[0m\033[?25h\033[?1049l");
    fflush(stdout);
    active=false;
}

static void show(int state, const char *s) {
    pthread_mutex_lock(&lock);
    stage=state;
    snprintf(speech,sizeof(speech),"%s",s);
    if (active) draw(0);
    else fprintf(stderr,"%s\n",s);
    pthread_mutex_unlock(&lock);
}

void say(const char *s) { show(WORK,s); }
void unplug(bool changed) {
    show(REMOVE,changed ? "Verified! Unplug the case" :
                          "Already set. Unplug the case");
}
void reconnect(void) { show(INSERT,"NOW plug back in"); }

int ask(volatile sig_atomic_t *cancel) {
    struct termios old, input;
    if (tcgetattr(STDIN_FILENO,&old)) return -1;
    input=old;
    input.c_lflag &= ~(ICANON|ECHO);
    input.c_cc[VMIN]=1;
    input.c_cc[VTIME]=0;
    if (tcsetattr(STDIN_FILENO,TCSAFLUSH,&input)) return -1;
    show(ANSWER, enabled ? "Did the LED come on?" : "Did the LED stay off?");
    int result=-1;
    while (!*cancel) {
        struct pollfd fd={.fd=STDIN_FILENO,.events=POLLIN};
        int r=poll(&fd,1,100);
        if (!r) continue;
        char key;
        if (r<0 || read(0,&key,1)!=1) break;
        if (key=='y'||key=='Y') { result=1; break; }
        if (key=='n'||key=='N') { result=0; break; }
    }
    tcsetattr(STDIN_FILENO,TCSAFLUSH,&old);
    return result;
}
