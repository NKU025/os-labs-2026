#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>
#include <stdio.h>

//lab6 function3 2412509 / 2413446
#define BIG_STRIDE (1U << 20)

// Unsigned subtraction wraps modulo 2^32. Active passes must be less
// than half a counter range apart for their ordering to be unambiguous.
static int proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *pa = le2proc(a, lab6_run_pool);
    struct proc_struct *pb = le2proc(b, lab6_run_pool);
    int32_t diff = (int32_t)(pa->lab6_stride - pb->lab6_stride);
    return (diff > 0) - (diff < 0);
}

static void stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc != idleproc && proc->rq == NULL);
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice) {
        proc->time_slice = rq->max_time_slice;
    }
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    proc->rq = rq;
    rq->proc_num++;
}

static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->lab6_run_pool != NULL && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static uint32_t stride_step(uint32_t priority)
{
    uint32_t step = BIG_STRIDE / (priority ? priority : 1);
    return step ? step : 1;
}

// pick_next charges a dispatch up front. A new child can set its own
// weight only after it runs. Reprice only a still-unused full slice;
// once a tick has elapsed, the new rate starts at the next dispatch.
static void stride_reweight(struct proc_struct *proc, uint32_t priority)
{
    if (proc->time_slice == MAX_TIME_SLICE && proc->runs > 0) {
        proc->lab6_stride -= stride_step(proc->lab6_priority);
        proc->lab6_stride += stride_step(priority);
    }
}

static struct proc_struct *stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL) return NULL;
    struct proc_struct *next = le2proc(rq->lab6_run_pool, lab6_run_pool);
    // schedule() removes this root before any other heap operation.
    next->lab6_stride += stride_step(next->lab6_priority);
    return next;
}

static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0) proc->time_slice--;
    if (proc->time_slice <= 0) proc->need_resched = 1;
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
    .reweight = stride_reweight,
};
