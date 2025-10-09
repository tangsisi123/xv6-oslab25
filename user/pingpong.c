#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  int p2c[2]; // parent -> child
  int c2p[2]; // child  -> parent
  if (pipe(p2c) < 0 || pipe(c2p) < 0) {
    fprintf(2, "pingpong: pipe failed\n");
    exit(1);
  }

  int child = fork();
  if (child < 0) {
    fprintf(2, "pingpong: fork failed\n");
    exit(1);
  }

  if (child == 0) {
    // ---- child ----
    close(p2c[1]); // close write end of p->c
    close(c2p[0]); // close read  end of c->p

    int parent_pid;
    if (read(p2c[0], &parent_pid, sizeof(parent_pid)) != sizeof(parent_pid)) {
      fprintf(2, "child: read failed\n");
      exit(1);
    }
    printf("%d: received ping from pid %d\n", getpid(), parent_pid);

    int mypid = getpid();
    if (write(c2p[1], &mypid, sizeof(mypid)) != sizeof(mypid)) {
      fprintf(2, "child: write failed\n");
      exit(1);
    }

    close(p2c[0]);
    close(c2p[1]);
    exit(0);
  } else {
    // ---- parent ----
    close(p2c[0]); // close read  end of p->c
    close(c2p[1]); // close write end of c->p

    int mypid = getpid();
    if (write(p2c[1], &mypid, sizeof(mypid)) != sizeof(mypid)) {
      fprintf(2, "parent: write failed\n");
      exit(1);
    }

    int child_pid;
    if (read(c2p[0], &child_pid, sizeof(child_pid)) != sizeof(child_pid)) {
      fprintf(2, "parent: read failed\n");
      exit(1);
    }
    printf("%d: received pong from pid %d\n", getpid(), child_pid);

    close(p2c[1]);
    close(c2p[0]);
    // 不使用 wait()，直接退出
    exit(0);
  }
}

