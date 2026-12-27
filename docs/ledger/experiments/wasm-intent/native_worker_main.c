#include "worker_probe.c"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){if(argc!=5)return 2;int n=(int)fread(input_ptr(),1,128*1024,stdin);int op=atoi(argv[1]),doc=atoi(argv[2]),form=atoi(argv[3]);long long utc=strtoll(argv[4],NULL,10);int r=intent_run(n,op,doc,form,utc,1234567);if(r<=0){fprintf(stderr,"Native worker result %d [%s]\n",r,(char*)error_ptr());return 1;}return fwrite(output_ptr(),1,r,stdout)==(size_t)r?0:1;}
