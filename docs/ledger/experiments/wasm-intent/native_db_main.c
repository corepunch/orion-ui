#include "db_probe.c"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){if(argc==2){printf("%d\n",db_i64_filter_legacy(strtoll(argv[1],NULL,10)));return 0;}int n=(int)fread(input_ptr(),1,128*1024,stdin);int r=db_roundtrip(n);if(r<=0){fprintf(stderr,"db result %d\n",r);return 1;}return fwrite(output_ptr(),1,r,stdout)==(size_t)r?0:1;}
