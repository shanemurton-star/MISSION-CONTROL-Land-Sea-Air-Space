#pragma once
struct mempool {unsigned id;};
void *mempool_alloc(struct mempool *,int,int);
void mempool_free(struct mempool *,void *);
