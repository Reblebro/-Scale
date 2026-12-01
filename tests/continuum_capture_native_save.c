// Test-only Linux capture of the immutable old game's own transient save.
// Never intercept a personal profile: both paths must be in an isolated
// CI scratch directory, and the native rename must already have succeeded.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int rename(const char *old_path, const char *new_path) {
    int (*actual)(const char *, const char *) = dlsym(RTLD_NEXT, "rename");
    if (!actual) { errno=ENOSYS; return -1; }
    const int result=actual(old_path,new_path);
    const int saved_errno=errno;
    const char *scope=getenv("CONTINUUM_CAPTURE_SCOPE");
    const char *output=getenv("CONTINUUM_CAPTURE_FILE");
    if (result==0 && scope && output && *scope) {
        size_t n=strlen(scope);
        const char *name=new_path+((strlen(new_path)>n)?n:strlen(new_path));
        if (strncmp(new_path,scope,n)==0 && *name=='/' &&
            strncmp(name+1,"frontier-qa-",12)==0 &&
            strlen(name)>5 && strcmp(name+strlen(name)-5,".save")==0 &&
            !strchr(name+1,'/')) {
            int in=open(new_path,O_RDONLY|O_NOFOLLOW);
            if (in>=0) {
                int out=open(output,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
                if (out>=0) {
                    char buffer[65536];
                    ssize_t count;
                    int ok=1;
                    while ((count=read(in,buffer,sizeof(buffer)))!=0) {
                        if (count<0) { if (errno==EINTR) continue; ok=0; break; }
                        ssize_t offset=0;
                        while(offset<count) {
                            ssize_t wrote=write(out,buffer+offset,(size_t)(count-offset));
                            if(wrote<0 && errno==EINTR) continue;
                            if(wrote<=0) {ok=0;break;}
                            offset+=wrote;
                        }
                        if(!ok)break;
                    }
                    if(fsync(out)!=0)ok=0;
                    close(out);
                    if(!ok)unlink(output);
                    else fprintf(stderr,"Continuum: captured actual historical QA save\n");
                }
                close(in);
            }
        }
    }
    errno=saved_errno;
    return result;
}
