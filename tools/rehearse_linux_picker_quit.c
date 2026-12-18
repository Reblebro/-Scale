#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int SDL_PollEvent(void *event) {
    static int (*real)(void *);
    static int v=-1, sent=0;
    static struct timespec start;
    if (!real) real=(int (*)(void *)) dlsym(RTLD_NEXT,"SDL_PollEvent");
    if (v<0) {
        char path[4096];
        ssize_t n=readlink("/proc/self/exe",path,sizeof(path)-1);
        if(n>=0)path[n]=0;
        const char *tag=getenv("SCALE_MENU_PROOF_TAG");
        char marker[72];
        int len=tag ? snprintf(marker,sizeof(marker),"/.scale-updates/versions/%s/",tag) : -1;
        v=n>0 && len>0 && (size_t)len<sizeof(marker) && strstr(path,marker)!=NULL;
        clock_gettime(CLOCK_MONOTONIC,&start);
        const char *log=getenv("SCALE_MENU_PROOF_LOG");
        if(log){
            FILE *f=fopen(log,"a");
            if(f){ fprintf(f,"%s\n",v?"candidate-event-loop":"baseline-event-loop"); fclose(f); }
        }
    }
    if(v && !sent && event){
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC,&now);
        if(now.tv_sec-start.tv_sec+(now.tv_nsec-start.tv_nsec)/1e9>1.5){
            *(uint32_t *)event=0x100; /* SDL_QUIT: normal user-initiated close equivalent */
            sent=1;
            return 1;
        }
    }
    return real?real(event):0;
}
