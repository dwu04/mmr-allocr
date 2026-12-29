#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

struct hdr {
    size_t sz;
    unsigned int is_free;
    union aligned_hdr *next;
};

union aligned_hdr {
    struct hdr hdr;
    alignas(16) char alignment[16];
};

typedef union aligned_hdr ahdr_t;

ahdr_t *head;
ahdr_t *tail;

pthread_mutex_t mut = PTHREAD_MUTEX_INITIALIZER;

ahdr_t *get_free_block(size_t sz) {
    ahdr_t *curr = head;

    while (curr) {
        if (curr->hdr.is_free && curr->hdr.sz >= sz) {
            return curr;
        }

        curr = curr->hdr.next;
    }

    return NULL;
}

void *my_malloc(size_t sz) {
    if (sz > INTPTR_MAX - sizeof(ahdr_t)) {
        errno = ENOMEM;
        return NULL;
    }

    pthread_mutex_lock(&mut);

    ahdr_t *hdr = get_free_block(sz);

    if (hdr) {
        hdr->hdr.is_free = 0;
        pthread_mutex_unlock(&mut);
        return (void *)(hdr + 1);
    }

    size_t total_sz = sizeof(ahdr_t) + sz;
    void *block = sbrk((intptr_t)total_sz);

    if (block == (void *)-1) {
        pthread_mutex_unlock(&mut);
        return NULL;
    }

    hdr = block;
    hdr->hdr.sz = sz;
    hdr->hdr.is_free = 0;
    hdr->hdr.next = NULL;

    if (!head) {
        head = hdr;
    }

    if (tail) {
        tail->hdr.next = hdr;
    }

    tail = hdr;
    pthread_mutex_unlock(&mut);

    return (void *)(hdr + 1);
}

void my_free(void *block) {
    if (!block) {
        return;
    }

    pthread_mutex_lock(&mut);

    void *pb = sbrk(0);
    ahdr_t *block_hdr = (ahdr_t *)block - 1;

    if ((char *)block +  block_hdr->hdr.sz == pb) {
        size_t tot_sz = sizeof(ahdr_t) + block_hdr->hdr.sz;

        if (sbrk(0 - (intptr_t)tot_sz) == (void *)-1) {
            perror("my_free:120 sbrk");
            pthread_mutex_unlock(&mut);
            return;
        }

        if (head != tail) {
            ahdr_t *curr = head;

            while (curr) {
                if (curr->hdr.next == tail) {
                    curr->hdr.next = NULL;
                    tail = curr;
                    break;
                }

                curr = curr->hdr.next;
            }

            pthread_mutex_unlock(&mut);
            return;
        }

        head = NULL;
        tail = NULL;
    } else {
        block_hdr->hdr.is_free = 1;
    }

    pthread_mutex_unlock(&mut);
}

int main(void) { 
    char *alloc = my_malloc(26);
    for (int i = 0; i < 26; ++i) {
        alloc[i] = i + 'A';
    }
    return 0;
}

