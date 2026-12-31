// The worker thread of sr_esp32.h. Empty for another platform, whose build may take in the folder.
#if defined(ESP_PLATFORM)

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "sr_esp32.h"
#include "sr_esp32_internal.h"

// The worker is a task on the core that the drawing task isn't on. It waits on start, takes job
// indices from next until none are left, then gives done. The semaphores order the job's fields
// before the worker reads them and the worker's writes before sr_esp32_run_parallel returns.
static struct
{
    TaskHandle_t worker;        // NULL until it has started
    SemaphoreHandle_t start;
    SemaphoreHandle_t done;
    sr_job_t job;
    void* data;
    uint32_t count;
    uint32_t next;              // the next job's index, atomic while jobs run
    uint32_t running;           // 1 while jobs run, which the fields above are then for; atomic
} pool;

// The probe is each thread's share of a run of jobs: a gap between two is a thread with none.
static void pool_work(void)
{
    SR_PROBE_BEGIN(pool_work);
    for (;;)
    {
        const uint32_t index = __atomic_fetch_add(&pool.next, 1u, __ATOMIC_RELAXED);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
    SR_PROBE_END(pool_work);
}

static void pool_worker(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        xSemaphoreTake(pool.start, portMAX_DELAY);
        pool_work();
        xSemaphoreGive(pool.done);
    }
}

// Returns false without the memory: it can be tried again. True if there is nothing to start.
static bool pool_start(void)
{
    if (portNUM_PROCESSORS < 2 || pool.worker != NULL) { return true; }
    if (pool.start == NULL) { pool.start = xSemaphoreCreateBinary(); }
    if (pool.done == NULL) { pool.done = xSemaphoreCreateBinary(); }
    if (pool.start == NULL || pool.done == NULL) { return false; }
    // The deepest jobs (the 3D scene's and the perf suite's) use about 3.3 KB of the stack.
    const BaseType_t core = xPortGetCoreID() == 0 ? 1 : 0;
    return xTaskCreatePinnedToCore(&pool_worker, "sr_worker", SR_ESP32_WORKER_STACK, NULL, uxTaskPriorityGet(NULL), &pool.worker, core) == pdPASS;
}

void sr_esp32_display_use_worker(sr_display_t* display)
{
    if (!pool_start())
    {
        ESP_LOGW("sr_esp32", "no internal RAM for the worker thread's stack: 3D is drawn on one core");
    }
    if (pool.worker != NULL)
    {
        display->run = &sr_esp32_run_parallel;
        display->run_threads = sr_esp32_thread_count();
    }
}

uint32_t sr_esp32_thread_count(void)
{
    return pool.worker != NULL ? 2 : 1;
}

// In IRAM: a frame runs jobs only a few times, so the instruction cache has lost this code by the
// next, and reading it from flash again would take about 17 us a run.
SR_HOT void sr_esp32_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    // Another task's jobs, or the one this is called from, have the pool. Not waited for, as a job
    // would wait for itself. A compare-exchange, as the allocators': GCC calls ESP-IDF's function
    // for each kind of atomic, and an exchange's would take 98 bytes more of IRAM.
    uint32_t idle = 0;
    if (!__atomic_compare_exchange_n(&pool.running, &idle, 1u, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
    {
        sr_run_serial(job, data, count);
        return;
    }
    pool.job = job;
    pool.data = data;
    pool.count = count;
    __atomic_store_n(&pool.next, 0u, __ATOMIC_RELAXED);
    const bool woken = count > 1 && pool.worker != NULL;
    if (woken) { xSemaphoreGive(pool.start); }
    pool_work();
    if (woken) { xSemaphoreTake(pool.done, portMAX_DELAY); }
    __atomic_store_n(&pool.running, 0u, __ATOMIC_RELEASE);
}

uint32_t sr_esp32_worker_stack_used(void)
{
    if (pool.worker == NULL) { return 0; }
    // A task's high-water mark is the least of its stack it has had left, in bytes on ESP-IDF.
    return SR_ESP32_WORKER_STACK - (uint32_t)uxTaskGetStackHighWaterMark(pool.worker);
}

#endif
