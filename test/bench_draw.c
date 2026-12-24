#define _GNU_SOURCE
#include <stdio.h>
#include <time.h>
#include "app.h"
#include "draw.h"
static uint16_t fb[SCREEN_W*SCREEN_H];
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(void){static App a;Events ev={0};app_init(&a);app_press(&a,B_BLUE,1000,42,&ev);uint32_t t=60000;
const char*N[]={"standing still","walking","menu"};
for(int m=0;m<3;m++){double sum=0,worst=0;int n=600;if(m==2)app_press(&a,B_RED,t,1,&ev);for(int i=0;i<n;i++){t+=33;if(m==1&&i%5==0){ev=(Events){0};a.g.hp=3;a.g.air=300;app_press(&a,(Button)((i/40)%4),t,1,&ev);}double s=now();draw_frame(&a,t,fb);double d=now()-s;sum+=d;if(d>worst)worst=d;}printf("%-15s avg %.2f ms, worst %.2f\n",N[m],sum/n,worst);}}
