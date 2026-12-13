#include "messages.h"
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
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t painter;
static enum { WORK, REMOVE, INSERT, ANSWER, BYE } stage;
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
    "          .-^~._",
    "      .-~'  /   '~.",
    "    .'    ,'  /    '.",
    "   /                 \\",
    "  . .-''''-.  .-''''-. .",
    " / /  /     \\/     /  \\ \\",
    " ==|  .@    ||    @.  |==",
    " | |  @@    ||    @@  | |",
    " .  \\      /__\\      /  .",
    "  \\  '----'(@@)'----'  /",
    "   '._      \\/      _.'",
    "      '~-.______.-~'",
    "       / \\+ : +/ \\",
    "      (   \\:+:/   )",
    "       |  |'-'|  |",
    "      (_._)   (_._)"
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
    "     /            /  /",
    "    /            /  /",
    "   /            /  /",
    "  /____________/  /",
    "  | *   [__]   | /",
    "  '------|-----'",
    ""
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
    "",
    ""
};

static void portrait(int top, int width, bool large, bool blink, bool light, bool color) {
    const char *sky = color ? "\033[1;38;5;117m" : "";
    const char *rose = color ? "\033[38;5;211m" : "";
    const char *reset = "\033[0m";
    const char *fur = color ? "\033[38;5;230m" : "";
    int center = (width-(large?25:21))/2+1;
    int dog_x = center < (large?26:17) ? (large?26:17) : center;
    int left = dog_x-(large?26:17)+1;
    for (int i=0; i<(large?16:9); ++i) {
        const char *dog = large ? pup[i] : small_pup[i];
        const char *box = large ? (i<14 ? enclosure[i+2] : "") : small_case[i];
        if (blink) {
            if (large && i==6) dog=" ==|        ||        |==";
            if (large && i==7) dog=" | |  --    ||    --  | |";
            if (!large && i==3) dog=" ( ==( -  )(  - )== )";
        }
        if (stage==INSERT && i==(large?12:6))
            box=large?"  '------------'":"  '-------'";
        printf("\033[%d;%dH%s",top+i,dog_x,fur);
        for (int x=0; dog[x]; x++) {
            bool lens = large ? i>=4 && i<=9 && (i==6 || (x>=3 && x<=21)) &&
                !(i>=8 && x>=11 && x<=14) : i>=2 && i<=4 && x>=3 && x<=17;
            bool scarf = large ? i>=12 && i<=14 && x>=9 && x<=15 : i>=7 && x>=8 && x<=13;
            bool eye = dog[x]=='@' || (i==6 && dog[x]=='.') ||
                (blink && i==7 && dog[x]=='-') || (!large && i==3 && (dog[x]=='o'||dog[x]=='-'));
            if (eye) printf("%s%c%s",reset,dog[x],fur);
            else if (dog[x]!=' ' && (lens || scarf))
                printf("%s%c%s%s",lens || dog[x]=='+' || dog[x]==':' ? sky : rose,dog[x],reset,fur);
            else putchar(dog[x]);
        }
        printf("%s\033[%dG",reset,left);
        for (; *box; box++) {
            if (*box=='*') printf("%s%s%s",light && color?"\033[1;38;5;33m":"",light?(color?"●":"*"):".",reset);
            else putchar(*box);
        }
    }
    // Curl toward the left margin, then cross beneath the paws to the right edge.
    int port=left+(large?9:7);
    int bend=top+(large?15:8);
    int loop=width*2/3;
    if (stage!=INSERT)
        for (int y=top+(large?13:7);y<bend;y++) printf("\033[%d;%dH|",y,port);
    printf("\033[%d;2H.",bend);
    for (int x=3;x<port-(stage==INSERT?3:0);x++) putchar('-');
    printf("%s",stage==INSERT?"]=":"'");
    printf("\033[%d;1H(\033[%d;%dH.----.",bend+1,bend+1,loop+1);
    printf("\033[%d;2H'",bend+2);
    for (int x=3;x<loop;x++) putchar('-');
    printf("X-----'");
    printf("\033[%d;%dH'",bend+3,loop+1);
    for (int x=loop+2;x<=width;x++) putchar('-');

}

// Published under lock with each frame so clicks follow terminal resizes.
static int answer_row, answer_bottom, yes_x, yes_end, no_x, no_end;

static void comparison(int w, int h) {
    bool big=w>=62 && h>=15;
    int width=big?27:(w-3)/2;
    int gap=big?6:2;
    yes_x=(w-width*2-gap)/2+1;
    yes_end=yes_x+width;
    no_x=yes_end+gap;
    no_end=no_x+width;
    answer_row=(h-(big?10:2))/2+2;
    answer_bottom=answer_row+(big?9:1);
    printf("\033[1m");
    line(answer_row-(big?2:1),w,speech);
    printf("\033[0m");
    const char *split=strstr(STEP_ANSWERS,"[n]");
    bool color=!getenv("NO_COLOR");
    for (int i=0;i<2;i++) {
        int x=i?no_x:yes_x;
        bool lit=i?!enabled:enabled;
        const char *blue=lit && color?"\033[1;38;5;33m":"";
        const char *lamp=lit?(color?"●":"*"):(color?"○":"o");
        if (big) {
            static const char *face[]={
                "     ___________________",
                "    /                   \\",
                "   /                     \\",
                "  /_______________________\\",
                " |                         |",
                " |             [______]    |",
                " |                         |",
                " '-------------------------'"
            };
            for (int j=0;j<8;j++)
                printf("\033[%d;%dH%s",answer_row+j,x,face[j]+1);
            printf("%s\033[%d;%dH%s\033[%d;%dH%s %s %s\033[%d;%dH%s\033[0m",
                   blue,answer_row+4,x+4,lit?"\\ | /":"     ",
                   answer_row+5,x+4,lit?"-":" ",lamp,lit?"-":" ",
                   answer_row+6,x+4,lit?"/ | \\":"     ");
        } else printf("\033[%d;%dH%s%s\033[0m",answer_row,x+width/2,blue,lamp);
        const char *label=i && split?split:STEP_ANSWERS;
        int n=!i && split?(int)(split-label):(int)strlen(label);
        while (n && label[n-1]==' ') n--;
        char part[sizeof(STEP_ANSWERS)];
        snprintf(part,sizeof(part),"%.*s",n,label);
        size_t bytes;
        int span=cells(part,width,&bytes);
        if (!split || part[bytes]) { strcpy(part,i?"[n]":"[y]"); span=3; }
        printf("\033[%d;%dH%s",answer_bottom,x+(width-span)/2,part);
    }
}

static uint64_t started;
static void draw(bool force) {
    unsigned tick=(unsigned)((clock_gettime_nsec_np(CLOCK_MONOTONIC)-started)/100000000);
    struct winsize size = {0};
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
    int w = size.ws_col ?: 80, h = size.ws_row ?: 24;
    bool blink = stage!=ANSWER && tick%32<2 && tick>=32;
    bool light = stage == WORK ? (tick/4)%2 : stage!=INSERT && enabled;
    bool large = w>=58 && h>=21;
    bool medium = w>=40 && h>=14;
    int rows = large?16:medium?9:1;
    int top = (h-rows-(medium?5:3))/2+1;
    const char *text=speech;
    const char *plain="\033[0m";
    static int prev_w,prev_h,prev_state;
    static bool prev_blink,prev_light;
    if (!force && w==prev_w && h==prev_h && prev_blink==blink &&
        prev_light==light && prev_state==(int)stage) return;
    prev_w=w; prev_h=h; prev_blink=blink; prev_light=light; prev_state=stage;
    printf("\033[0m\033[2J");
    answer_row=0;
    if (w<20 || h<6) {
        line(1,w,STEP_RESIZE);
        fflush(stdout);
        return;
    }
    if (stage==ANSWER) { comparison(w,h); fflush(stdout); return; }
    if (medium) portrait(top,w,large,blink,light,!getenv("NO_COLOR"));
    else {
        char compact[64];
        snprintf(compact,sizeof(compact),"%s  [%c]",blink?"(-)@(-)":"(o)@(o)",light?'*':'.');
        line(top,w,compact);
    }
    int dog_x=(w-(large?25:21))/2+1;
    if (dog_x<(large?26:17)) dog_x=large?26:17;
    top += rows + (medium?3:1);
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
        int span=cells(part,w,&n);
        int x=dog_x+(large?12:10)-span/2;
        if (medium && x>0 && x+span<=w)
            printf("\033[%d;%dH%s",top++,x,part);
        else line(top++,w,part);
        text+=n;
        while (*text==' ' || *text=='\n') text++;
    }
    printf("%s",plain);
    fflush(stdout);
}

static void *paint(void *unused) {
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&lock);
        if (quit) { pthread_mutex_unlock(&lock); break; }
        draw(false);
        pthread_mutex_unlock(&lock);
        // Sleep to the next frame boundary so scheduling delays cannot accumulate.
        uint64_t elapsed=clock_gettime_nsec_np(CLOCK_MONOTONIC)-started;
        usleep((useconds_t)(100000-elapsed%100000000/1000));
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
    started=clock_gettime_nsec_np(CLOCK_MONOTONIC);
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
    if (state==ANSWER) printf("\033[?1000h\033[?1006h");
    stage=state;
    snprintf(speech,sizeof(speech),"%s",s);
    if (active) draw(true);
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
    char seq[48];
    size_t used=0;
    while (!*cancel) {
        struct pollfd fd={.fd=STDIN_FILENO,.events=POLLIN};
        int r=poll(&fd,1,100);
        if (!r) { used=0; continue; }
        char key;
        if (r<0 || read(0,&key,1)!=1) break;
        if (key=='\033') { used=1; continue; }
        if (used) {
            if (used==sizeof(seq)-1) { used=0; continue; }
            seq[used++]=key;
            if (key=='m' || key=='M') {
                seq[used]=0;
                unsigned x,y;
                int end=0;
                if (sscanf(seq+1,"[<0;%5u;%5um%n",&x,&y,&end)==2 && end==(int)used-1) {
                    pthread_mutex_lock(&lock);
                    if (answer_row && (int)y>=answer_row && (int)y<=answer_bottom) {
                        if ((int)x>=yes_x && (int)x<yes_end) result=1;
                        if ((int)x>=no_x && (int)x<no_end) result=0;
                    }
                    pthread_mutex_unlock(&lock);
                }
                used=0;
                if (result>=0) break;
            } else if (!strchr("[<0123456789;",key)) used=0;
            continue;
        }
        if (key=='y'||key=='Y') { result=1; break; }
        if (key=='n'||key=='N') { result=0; break; }
    }
    printf("\033[?1006l\033[?1000l");
    fflush(stdout);
    tcsetattr(STDIN_FILENO,TCSAFLUSH,&old);
    if (result>=0) {
        show(BYE,STEP_BYE);
        for (int i=0;i<20 && !*cancel;i++) usleep(100000);
    }
    return result;
}
