#pragma once
#include <stdbool.h>
#include <signal.h>
void screen_start(bool on);
void screen_stop(void);
void say(const char *);
void unplug(bool changed);
void reconnect(void);
int ask(volatile sig_atomic_t *cancel);
