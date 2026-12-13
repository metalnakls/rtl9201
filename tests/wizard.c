#include "wizard.h"
#include "messages.h"
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv) {
    (void)argv;
    volatile sig_atomic_t cancel=0;
    screen_start(argc>1);
    say(STEP_FIND);
    usleep(1300000);
    say(STEP_READ);
    usleep(1200000);
    say(STEP_VERIFY);
    usleep(1300000);
    unplug(argc==1);
    usleep(250000);
    reconnect();
    usleep(250000);
    int answer=ask(&cancel);
    screen_stop();
    printf("answer=%d\n",answer);
    return answer<0;
}
