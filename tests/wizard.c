#include "wizard.h"
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv) {
    (void)argv;
    volatile sig_atomic_t cancel=0;
    screen_start(argc>1);
    say("I'm reading the case twice");
    usleep(3800000);
    unplug(argc==1);
    usleep(250000);
    reconnect();
    usleep(250000);
    int answer=ask(&cancel);
    screen_stop();
    printf("answer=%d\n",answer);
    return answer<0;
}
