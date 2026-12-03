
#include "common.h"
#include <stdio.h>    
/* ---------------------------------------------------------------------
 * queue_init - prepare an empty queue.
 * ------------------------------------------------------------------ */
void queue_init(queue_t *q)
{
    q->head = 0;
    q->tail = 0;
    //how many messages are queued
    q->count = 0;
    q->shutdown = 0;

    //when first initialized the lock is unlocked
    pthread_mutex_init(&q->lock, NULL);

    //count == 0 so queue is empty
    pthread_cond_init(&q->item_avail, NULL);

    //shutdown == 0 so its accepting work
    pthread_cond_init(&q->slot_avail, NULL);
}


/* ---------------------------------------------------------------------
 * queue_destroy - release the mutex and condition variables.
 * ------------------------------------------------------------------ */
void queue_destroy(queue_t *q)
{
    pthread_mutex_destroy(&q->lock);
    pthread_cond_destroy(&q->item_avail);
    pthread_cond_destroy(&q->slot_avail);
}


/* ---------------------------------------------------------------------
 * queue_push - append one line. Blocks while the queue is full.
 * ------------------------------------------------------------------ */
int queue_push(queue_t *q, const char *line)
{
    /*acquire lock*/
    pthread_mutex_lock(&q->lock);

    while(q->count == QUEUE_CAP && !q->shutdown){
        pthread_cond_wait(&q->slot_avail, &q->lock);
    }

    if(q->shutdown){
        pthread_mutex_unlock(&q->lock);
        return 0;
    }
    /*Critical Section*/
    //copy message into queue
    snprintf(q->buf[q->tail].line, MAX_LINE + 1, "%s", line);
    q->tail = (q->tail + 1) % QUEUE_CAP;
    q->count++;
    /*signals a worker to wake up*/
    pthread_cond_signal(&q->item_avail);

    /*release lock*/
    pthread_mutex_unlock(&q->lock);
    return 1;
}


/* ---------------------------------------------------------------------
 * queue_pop - take the oldest line. Blocks while the queue is empty.
 * ------------------------------------------------------------------ */
int queue_pop(queue_t *q, msg_t *out)
{
    pthread_mutex_lock(&q->lock);
    
    while(q->count == 0 && !q->shutdown){
        pthread_cond_wait(&q->item_avail, &q->lock);
    }

    if(q->count == 0){
        pthread_mutex_unlock(&q->lock);
        return 0;
    }

    *out = q->buf[q->head];
    q->head = (q->head + 1) % QUEUE_CAP;
    q->count--;

    /*signlas dispatcher to wake up*/
    pthread_cond_signal(&q->slot_avail);
    pthread_mutex_unlock(&q->lock);
    return 1;

}

/* ---------------------------------------------------------------------
 * queue_shutdown - tell everyone to stop.
 * ------------------------------------------------------------------ */
void queue_shutdown(queue_t *q)
{
    pthread_mutex_lock(&q->lock);
    q->shutdown = 1;
    /*signal every worker to wake up*/
    pthread_cond_broadcast(&q->item_avail);
    pthread_cond_broadcast(&q->slot_avail);
    
    pthread_mutex_unlock(&q->lock);
}

/* ---------------------------------------------------------------------
 * queue_depth - current number of queued messages, for `logctl status`.
 * ------------------------------------------------------------------ */
size_t queue_depth(queue_t *q)
{
    size_t queue_count;
    pthread_mutex_lock(&q->lock);
    queue_count = q->count;
    pthread_mutex_unlock(&q->lock);
    return queue_count;
}
