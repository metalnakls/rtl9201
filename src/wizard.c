#include "steps.h"
#include "wizard.h"

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <termios.h>
#include <string.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <locale.h>
#include <wchar.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t painter;
static enum { WORK, REMOVE, INSERT, ANSWER } stage;
static bool enabled, quit, active;
static char speech[512];

// Work in terminal cells. Editorial text can contain multibyte characters.
static int cells(const char *text, int limit, size_t *bytes) {
    mbstate_t state = {0};
    int used=0;
    size_t i=0;
    while (text[i]) {
        wchar_t wc;
        size_t n=mbrtowc(&wc,text+i,MB_CUR_MAX,&state);
        if (n==(size_t)-1 || n==(size_t)-2) break;
        int width=wcwidth(wc);
        if (width<0 || width>limit-used) break;
        used+=width;
        i+=n;
    }
    *bytes=i;
    return used;
}

static void line(int row, int width, const char *s) {
    int length;
    size_t bytes;
    length=cells(s,width-1,&bytes);
    printf("\033[%d;%dH%.*s", row, width > length ? (width-length)/2+1 : 1, (int)bytes, s);
}

static const char *const pup[] = {
    "            _..-~^~-.._",
    "        .-~'  /   \\    '~.",
    "     .-'    .'     '      '-.",
    "   .'                        '.",
    "  /   .-\"\"\"\"-.      .-\"\"\"\"-.    \\",
    " /  .'  /     '. .'     /  '.   \\",
    "( ==|    .@    |-|    @.    |==  )",
    " )  |    @@    | |    @@    |   (",
    "(   '.        /___\\        .'    )",
    " \\    '-.__.-'(@@@)'-.__.-'     /",
    "  '._    .    '---'    .    _.'",
    "     '~._  '-._/ \\_.-'  _.~'",
    "        /'~-._______.-~'\\",
    "       (   . \\+ + +/ .   )",
    "        \\  |  \\ + /  |  /",
    "        (_._)  '-'  (_._)"
};
static const char *const enclosure[] = {
    "",
    "",
    "",
    "",
    "",
    "",
    "        _____________",
    "       /            /|",
    "      /            / |",
    "     /  rtl9201   /  /",
    "    /            /  /",
    "   /            /  /",
    "  /____________/  /",
    "  | *   [__]   | /",
    "  '------|-----'",
    "         '--------[="
};
static const char *const small_pup[] = {
    "       _.-~~-._",
    "    .-'        '-.",
    "  .'  .--.  .--.  '.",
    " ( ==( o  )(  o )== )",
    "  )   '--'@@'--'   (",
    "  '._     ww     _.'",
    "     '~-.____.-~'",
    "     (_)\\ :: /(_)",
    "     (_/ '--' \\_)"
};
static const char *const small_case[] = {
    "",
    "",
    "    ________",
    "   /       /|",
    "  /_______/ /",
    "  | *  =  |/",
    "  '----|--'",
    "       '--[=",
    ""
};

static void portrait(int top, int width, bool large, bool blink, bool light, bool color) {
    const char *sky = color ? "\033[1;38;5;117m" : "";
    const char *rose = color ? "\033[38;5;211m" : "";
    const char *reset = "\033[0m";
    int left = (width - (large ? 60 : 37))/2 + 1;
    for (int i=0; i<(large?16:9); ++i) {
        const char *dog = large ? pup[i] : small_pup[i];
        const char *box = large ? enclosure[i] : small_case[i];
        if (blink) {
            if (large && i==6) dog="( ==|          |-|          |==  )";
            if (large && i==7) dog=" )  |    --    | |    --    |   (";
            if (!large && i==3) dog=" ( ==( -  )(  - )== )";
        }
        if (stage==INSERT) {
            if (i==(large?14:6)) box=large?"  '------------'":"  '-------'";
            if (i==(large?15:7)) box=large?"            [=------":"       [=---";
        }
        printf("\033[%d;%dH",top+i,left);
        for (int x=0; dog[x]; x++) {
            bool lens = large ? i>=4 && i<=9 && x>=2 && x<=30 &&
                !(i>=8 && x>=14 && x<=18) : i>=2 && i<=4 && x>=3 && x<=17;
            bool scarf = large ? i>=13 && x>=13 && x<=19 : i>=7 && x>=8 && x<=13;
            if (dog[x]=='@' || (i==6 && dog[x]=='.') ||
                (blink && i==7 && dog[x]=='-') || (!large && i==3 && (dog[x]=='o'||dog[x]=='-')))
                lens=false;
            if (dog[x]!=' ' && (lens || scarf))
                printf("%s%c%s",lens ? sky : rose,dog[x],reset);
            else putchar(dog[x]);
        }
        printf("\033[%dG",left+(large ? 38 : 25));
        for (; *box; box++) {
            if (*box=='*') printf("%s%s%s",light?sky:"",light?"*":".",reset);
            else putchar(*box);
        }
    }
}

static void draw(unsigned tick) {
    struct winsize size = {0};
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
    int w = size.ws_col ?: 80, h = size.ws_row ?: 24;
    bool blink = tick%43 == 31 || tick%43 == 32 || tick%43 == 37;
    bool light = stage == WORK ? (!enabled && (tick/4)%2) : stage!=INSERT && enabled;
    bool large = w>=64 && h>=21;
    bool medium = w>=40 && h>=14;
    int rows = large?16:medium?9:1;
    int top = (h-rows-3)/2+1;
    const char *text=speech;
    const char *plain="\033[0m";
    static int prev_w,prev_h,prev_state;
    static bool prev_blink,prev_light;
    if (tick && w==prev_w && h==prev_h && prev_blink==blink &&
        prev_light==light && prev_state==(int)stage) return;
    prev_w=w; prev_h=h; prev_blink=blink; prev_light=light; prev_state=stage;
    printf("\033[0m\033[2J");
    if (w<20 || h<6) {
        line(1,w,STEP_RESIZE);
        fflush(stdout);
        return;
    }
    if (medium) portrait(top,w,large,blink,light,!getenv("NO_COLOR"));
    else {
        char compact[64];
        snprintf(compact,sizeof(compact),"%s  [%c]",blink?"(-)@(-)":"(o)@(o)",light?'*':'.');
        line(top,w,compact);
    }
    top += rows + 1;
    printf("\033[1m");
    int limit = w > 6 ? w-4 : 1;
    while (*text && top <= h) {
        size_t n;
        cells(text,limit,&n);
        if (!n) break;
        if (text[n] && text[n]!='\n') {
            size_t end=n;
            while (end && text[end]!=' ') --end;
            if (end) n=end;
        }
        char part[sizeof(speech)];
        memcpy(part,text,(size_t)n);
        part[n]=0;
        line(top++,w,part);
        text+=n;
        while (*text==' ' || *text=='\n') text++;
    }
    printf("%s",plain);
    if (stage == ANSWER && top <= h)
        line(top,w,STEP_ANSWERS);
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
    setlocale(LC_CTYPE,"en_US.UTF-8");
    enabled=on;
    if (!isatty(STDOUT_FILENO) || !isatty(STDIN_FILENO)) return;
    setvbuf(stdout,NULL,_IOFBF,16384);
    printf("\033[?1049h\033[?25l");
    snprintf(speech,sizeof(speech),"%s",STEP_FIND);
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
    show(REMOVE,changed ? STEP_UNPLUG :
                          STEP_ALREADY_SET);
}
void reconnect(void) { show(INSERT,STEP_RECONNECT); }

int ask(volatile sig_atomic_t *cancel) {
    struct termios old, input;
    if (tcgetattr(STDIN_FILENO,&old)) return -1;
    input=old;
    input.c_lflag &= ~(ICANON|ECHO);
    input.c_cc[VMIN]=1;
    input.c_cc[VTIME]=0;
    if (tcsetattr(STDIN_FILENO,TCSAFLUSH,&input)) return -1;
    show(ANSWER, enabled ? STEP_CONFIRM_ON : STEP_CONFIRM_OFF);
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
