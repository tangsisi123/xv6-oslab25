#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if(argc < 2){
    //错误提示
    fprintf(2, "Usage: sleep <ticks>\n");
    exit(1);
  }

  int ticks = atoi(argv[1]); 
  sleep(ticks);              
  printf("nothing happens for a little while\n");
  exit(0);
}

