// The thread pool of thread_pool.h, on each system's own threads and semaphores.
//
// Each worker waits on start, takes job indices from next until none are left, then posts done.
// The semaphores order the job's fields before the workers read them and the workers' writes
// before thread_pool_run returns.
//
// No __thread variables: macOS never unloads a library that has any, and the Unity package's is
// loaded again after each build.
#include <assert.h>
#include "thread_pool.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <unistd.h>
#else
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#endif

#define POOL_WORKERS_MAX (THREAD_POOL_THREADS_MAX - 1)

#if defined(_WIN32)

typedef HANDLE pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { *semaphore = CreateSemaphoreW(NULL, 0, POOL_WORKERS_MAX, NULL); }
static void pool_semaphore_post(pool_semaphore_t* semaphore, uint32_t count) { ReleaseSemaphore(*semaphore, (LONG)count, NULL); }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { WaitForSingleObject(*semaphore, INFINITE); }
static void pool_semaphore_destroy(pool_semaphore_t* semaphore) { CloseHandle(*semaphore); }

typedef HANDLE pool_thread_t;
#define POOL_WORKER DWORD WINAPI

static bool pool_thread_create(pool_thread_t* thread, DWORD (WINAPI *run)(void*), void* data)
{
    *thread = CreateThread(NULL, 0, run, data, 0, NULL);
    return *thread != NULL;
}

static void pool_thread_join(pool_thread_t thread)
{
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}

#else

// macOS has no unnamed POSIX semaphores: sem_init fails.
#if defined(__APPLE__)
typedef dispatch_semaphore_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { *semaphore = dispatch_semaphore_create(0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore, uint32_t count) { while (count-- > 0) { dispatch_semaphore_signal(*semaphore); } }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { dispatch_semaphore_wait(*semaphore, DISPATCH_TIME_FOREVER); }
static void pool_semaphore_destroy(pool_semaphore_t* semaphore) { dispatch_release(*semaphore); }
#else
typedef sem_t pool_semaphore_t;
static void pool_semaphore_init(pool_semaphore_t* semaphore) { sem_init(semaphore, 0, 0); }
static void pool_semaphore_post(pool_semaphore_t* semaphore, uint32_t count) { while (count-- > 0) { sem_post(semaphore); } }
static void pool_semaphore_wait(pool_semaphore_t* semaphore) { while (sem_wait(semaphore) != 0) {} }
static void pool_semaphore_destroy(pool_semaphore_t* semaphore) { sem_destroy(semaphore); }
#endif

typedef pthread_t pool_thread_t;
#define POOL_WORKER void*

static bool pool_thread_create(pool_thread_t* thread, void* (*run)(void*), void* data)
{
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
#if defined(__APPLE__)
    // As urgent as an app's main thread, which waits for them: otherwise macOS may keep them on the
    // slower processors.
    pthread_attr_set_qos_class_np(&attributes, QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    const bool created = pthread_create(thread, &attributes, run, data) == 0;
    pthread_attr_destroy(&attributes);
    return created;
}

static void pool_thread_join(pool_thread_t thread)
{
    pthread_join(thread, NULL);
}

#endif

static struct
{
    pool_thread_t threads[POOL_WORKERS_MAX];
    uint32_t workers;                   // how many there are: the semaphores exist once there is one
    pool_semaphore_t start;
    pool_semaphore_t done;
    void (*started)(uint32_t thread);
    bool stopping;
    sr_job_t job;
    void* data;
    uint32_t count;
    uint32_t next;                      // the next job's index, atomic while jobs run
} pool;

// The probe is each thread's share of a run of jobs: a gap between two is a thread with none.
static void pool_work(void)
{
    SR_PROBE_BEGIN(pool_work);
    for (;;)
    {
        const uint32_t index = SR_ATOMIC_INCREMENT32(&pool.next) - 1;
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
    SR_PROBE_END(pool_work);
}

static POOL_WORKER pool_worker(void* data)
{
    if (pool.started != NULL) { pool.started((uint32_t)(uintptr_t)data); }
    pool_semaphore_post(&pool.done, 1);
    for (;;)
    {
        pool_semaphore_wait(&pool.start);
        if (pool.stopping) { return 0; }
        pool_work();
        pool_semaphore_post(&pool.done, 1);
    }
}

uint32_t thread_pool_processors(void)
{
#if defined(_WIN32)
    const int64_t processors = (int64_t)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    const int64_t processors = (int64_t)sysconf(_SC_NPROCESSORS_ONLN);
#endif
    return processors < 1 ? 1 : processors > THREAD_POOL_THREADS_MAX ? THREAD_POOL_THREADS_MAX : (uint32_t)processors;
}

uint32_t thread_pool_start(uint32_t threads, void (*started)(uint32_t thread))
{
    assert(threads >= 1 && threads <= THREAD_POOL_THREADS_MAX);
    const uint32_t before = pool.workers;
    if (before + 1 >= threads) { return before + 1; }
    if (before == 0)
    {
        pool_semaphore_init(&pool.start);
        pool_semaphore_init(&pool.done);
    }
    pool.started = started;
    while (pool.workers + 1 < threads && pool_thread_create(&pool.threads[pool.workers], &pool_worker, (void*)(uintptr_t)(pool.workers + 1))) { ++pool.workers; }
    // Each posts done once it has called started.
    for (uint32_t i = before; i < pool.workers; ++i) { pool_semaphore_wait(&pool.done); }
    if (pool.workers == 0)
    {
        pool_semaphore_destroy(&pool.start);
        pool_semaphore_destroy(&pool.done);
    }
    return pool.workers + 1;
}

void thread_pool_run(uint32_t threads, sr_job_t job, void* data, uint32_t count)
{
    assert(threads >= 1);
    pool.job = job;
    pool.data = data;
    pool.count = count;
    pool.next = 0;
    // No more workers than there are jobs for, beside this thread's.
    uint32_t woken = threads - 1 < pool.workers ? threads - 1 : pool.workers;
    if (woken >= count) { woken = count > 0 ? count - 1 : 0; }
    if (woken > 0) { pool_semaphore_post(&pool.start, woken); }
    pool_work();
    for (uint32_t i = 0; i < woken; ++i) { pool_semaphore_wait(&pool.done); }
}

void thread_pool_stop(void)
{
    if (pool.workers == 0) { return; }
    pool.stopping = true;
    pool_semaphore_post(&pool.start, pool.workers);
    for (uint32_t i = 0; i < pool.workers; ++i) { pool_thread_join(pool.threads[i]); }
    pool_semaphore_destroy(&pool.start);
    pool_semaphore_destroy(&pool.done);
    pool.workers = 0;
    pool.stopping = false;
}
