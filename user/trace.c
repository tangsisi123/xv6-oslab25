#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if(argc < 3){
    fprintf(2, "usage: trace MASK cmd [args...]\n");
    exit(1);
  }
  int mask = atoi(argv[1]);
  if(trace(mask) < 0){
    fprintf(2, "trace: set mask failed\n");
    exit(1);
  }
  // 把 cmd 当作新程序执行；argv[2] 开始都是它的参数
  exec(argv[2], &argv[2]);
  // exec 失败才会走到这里
  fprintf(2, "trace: exec %s failed\n", argv[2]);
  exit(1);
}

