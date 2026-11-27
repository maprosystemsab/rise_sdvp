#pragma once
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
extern char sim_senaste[200]; extern int sim_antal_vagras; extern bool sim_tyst;
#define commands_printf(...) do{snprintf(sim_senaste,sizeof(sim_senaste),__VA_ARGS__);if(!sim_tyst)printf("    [%5.2fs] %s\n",sim_now/10000.0,sim_senaste);if(strstr(sim_senaste,"start vagras"))sim_antal_vagras++;}while(0)
static inline void commands_send_packet(unsigned char*d,unsigned int l){(void)d;(void)l;}
