#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 13

char *bcachelockname[NBUCKET] = {
  "bcache0", "bcache1", "bcache2", "bcache3",
  "bcache4", "bcache5", "bcache6", "bcache7",
  "bcache8", "bcache9", "bcache10", "bcache11",
  "bcache12", 
};



struct bcache_bucket {
  struct spinlock lock;
  struct buf head;    
};

// 修改bcache的结构 变成hash table
struct {
  struct buf buf[NBUF];
  struct bcache_bucket bucket[NBUCKET];
} bcache;

void binit(void)
{
  // TODO: modify here
  struct buf *b;

  for(int i = 0; i < NBUCKET; i++){
    initlock(&bcache.bucket[i].lock, bcachelockname[i]);  // 名字以 bcache 开头
    bcache.bucket[i].head.prev = &bcache.bucket[i].head;
    bcache.bucket[i].head.next = &bcache.bucket[i].head;
  }

  for(b = bcache.buf; b < bcache.buf + NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    b->refcnt = 0;
    b->valid = 0;
    b->dev = 0;
    b->blockno = 0;
    // 初始可以把所有 buf 放到 bucket[0] 的空闲链表里
    b->next = bcache.bucket[0].head.next;
    b->prev = &bcache.bucket[0].head;
    bcache.bucket[0].head.next->prev = b;
    bcache.bucket[0].head.next = b;
  }
}

static int
hash(uint dev, uint blockno)
{
  return (dev + blockno) % NBUCKET;
}


// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  int idx = hash(dev, blockno);
  struct bcache_bucket *buck = &bcache.bucket[idx];
  struct buf *b;
  struct buf *victim = 0;
  int victim_idx = -1;

  // 1. 先在对应的 bucket 里找有没有已经缓存的块（命中路径）
  acquire(&buck->lock);
  for(b = buck->head.next; b != &buck->head; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&buck->lock);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&buck->lock);

  // 2. 没命中：在所有 bucket 中找一个 refcnt==0 的 buffer 当 victim
  for(int i = 0; i < NBUCKET && victim == 0; i++){
    struct bcache_bucket *bk = &bcache.bucket[i];

    acquire(&bk->lock);
    // 从该 bucket 的 LRU 尾部往前找（越靠后越“旧”）
    for(b = bk->head.prev; b != &bk->head; b = b->prev){
      if(b->refcnt == 0){
        // 从原 bucket 中摘出来
        b->prev->next = b->next;
        b->next->prev = b->prev;
        victim = b;
        victim_idx = i;        // 记下 victim 原来的 bucket
        release(&bk->lock);
        break;
      }
    }
    if(victim == 0)
      release(&bk->lock);
  }

  if(victim == 0)
    panic("bget: no buffers");

  // 3. 拿到 victim 后，再次检查目标 bucket：防止别人已经插入了同一个 block
  buck = &bcache.bucket[idx];
  acquire(&buck->lock);
  for(b = buck->head.next; b != &buck->head; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      // 有人已经插入了这个块，我们直接用它
      b->refcnt++;
      release(&buck->lock);

      // 把刚才摘出来的 victim 放回它原来的 bucket，当作空闲页
      struct bcache_bucket *vbuck = &bcache.bucket[victim_idx];
      acquire(&vbuck->lock);
      victim->refcnt = 0;
      victim->valid = 0;
      victim->next = vbuck->head.next;
      victim->prev = &vbuck->head;
      vbuck->head.next->prev = victim;
      vbuck->head.next = victim;
      release(&vbuck->lock);

      acquiresleep(&b->lock);
      return b;
    }
  }

  // 4. 仍然没有这个块，说明我们可以安全地用 victim 来缓存它
  victim->dev = dev;
  victim->blockno = blockno;
  victim->valid = 0;
  victim->refcnt = 1;

  // 头插到该 bucket 的链表（表示最近使用）
  victim->next = buck->head.next;
  victim->prev = &buck->head;
  buck->head.next->prev = victim;
  buck->head.next = victim;

  release(&buck->lock);

  acquiresleep(&victim->lock);
  return victim;
}



// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);
  int idx = hash(b->dev, b->blockno);
  struct bcache_bucket *buck = &bcache.bucket[idx];

  acquire(&buck->lock);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    b->next->prev = b->prev;
    b->prev->next = b->next;
    b->next = buck->head.next;
    b->prev = &buck->head;
    buck->head.next->prev = b;
    buck->head.next = b;
  }
  
  release(&buck->lock);
}

void
bpin(struct buf *b)
{
  int idx = hash(b->dev, b->blockno);
  struct bcache_bucket *buck = &bcache.bucket[idx];

  acquire(&buck->lock);
  b->refcnt++;
  release(&buck->lock);
}


void
bunpin(struct buf *b)
{
  int idx = hash(b->dev, b->blockno);
  struct bcache_bucket *buck = &bcache.bucket[idx];

  acquire(&buck->lock);
  b->refcnt--;
  release(&buck->lock);
}