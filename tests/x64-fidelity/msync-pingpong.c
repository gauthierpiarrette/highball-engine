/* Wait timings and checks for an msync comparison: an event ping-pong, eight threads on a semaphore and a mutex,
 * WaitAny/WaitAll, APCs to an alertable wait, and a mutex abandoned by an exiting thread, waited on alone and in a
 * WaitAll. The timings are INFO lines; run on the same engine with and without WINEMSYNC=1. */
#include "fid.h"

enum { ROUNDS = 200000, WORKERS = 8, PER_WORKER = 20000, APCS = 1000, TIMEOUT = 5000 };

static HANDLE ev_a, ev_b, sem, mtx, done_ev, abandon_mtx;
static volatile LONG counter, apc_count;

static DWORD WINAPI pingpong(void *arg)
{
    for (int i = 0; i < ROUNDS; i++)
    {
        if (WaitForSingleObject(ev_a, TIMEOUT) != WAIT_OBJECT_0) return 1;
        SetEvent(ev_b);
    }
    return 0;
}

static DWORD WINAPI worker(void *arg)
{
    for (int i = 0; i < PER_WORKER; i++)
    {
        WaitForSingleObject(sem, INFINITE);
        WaitForSingleObject(mtx, INFINITE);
        counter++;
        ReleaseMutex(mtx);
    }
    return 0;
}

static void CALLBACK apc(ULONG_PTR data)
{
    InterlockedIncrement(&apc_count);
}

static DWORD WINAPI alertable(void *arg)
{
    while (WaitForSingleObjectEx(done_ev, INFINITE, TRUE) == WAIT_IO_COMPLETION) ;
    return 0;
}

/* Takes the mutex and exits without releasing it. */
static DWORD WINAPI abandon(void *arg)
{
    return WaitForSingleObject(abandon_mtx, TIMEOUT) == WAIT_OBJECT_0 ? 0 : 1;
}

/* WaitAll on a set holding an abandoned mutex, in its own thread so that a wait which never returns is a FAIL
 * here instead of a hung test. Windows answers WAIT_ABANDONED_0 + an index below the count at once. */
static HANDLE waitall_set[2];
static volatile DWORD waitall_result, waitall_timeout;
static volatile LONG waitall_released;

static DWORD WINAPI waitall_abandoned(void *arg)
{
    DWORD r = WaitForMultipleObjects(2, waitall_set, TRUE, waitall_timeout);
    waitall_result = r;
    /* the WaitAll owns the mutex now, so this thread can release it */
    if (r >= WAIT_ABANDONED_0 && r < WAIT_ABANDONED_0 + 2) waitall_released = ReleaseMutex(abandon_mtx) ? 1 : 0;
    return 0;
}

static double seconds(LARGE_INTEGER t0, LARGE_INTEGER t1, LARGE_INTEGER f)
{
    return (double)(t1.QuadPart - t0.QuadPart) / (double)f.QuadPart;
}

int main(void)
{
    LARGE_INTEGER f, t0, t1;
    HANDLE th, w[WORKERS], objs[3], at;
    int ok = 1;

    fid_name = "msync-pingpong";
    QueryPerformanceFrequency(&f);

    ev_a = CreateEventW(NULL, FALSE, FALSE, NULL);
    ev_b = CreateEventW(NULL, FALSE, FALSE, NULL);
    th = CreateThread(NULL, 0, pingpong, NULL, 0, NULL);
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < ROUNDS && ok; i++)
    {
        SetEvent(ev_a);
        ok = WaitForSingleObject(ev_b, TIMEOUT) == WAIT_OBJECT_0;
    }
    QueryPerformanceCounter(&t1);
    fid_check(ok && WaitForSingleObject(th, TIMEOUT) == WAIT_OBJECT_0, "pingpong", "a round trip timed out");
    fid_info("pingpong.us", "%.1f us per round trip", 1e6 * seconds(t0, t1, f) / ROUNDS);

    sem = CreateSemaphoreW(NULL, 0, WORKERS * PER_WORKER, NULL);
    mtx = CreateMutexW(NULL, FALSE, NULL);
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < WORKERS; i++) w[i] = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    for (int i = 0; i < WORKERS * PER_WORKER; i += 100) ReleaseSemaphore(sem, 100, NULL);
    fid_check(WaitForMultipleObjects(WORKERS, w, TRUE, 30000) == WAIT_OBJECT_0, "workers.waitall", "workers did not finish");
    QueryPerformanceCounter(&t1);
    fid_check(counter == WORKERS * PER_WORKER, "workers.counter", "counter=%ld, expected %d", counter, WORKERS * PER_WORKER);
    fid_info("workers.s", "%.3f s for %d threads x %d", seconds(t0, t1, f), WORKERS, PER_WORKER);

    objs[0] = CreateEventW(NULL, TRUE, FALSE, NULL);
    objs[1] = CreateSemaphoreW(NULL, 1, 1, NULL);
    objs[2] = CreateEventW(NULL, TRUE, FALSE, NULL);
    fid_check(WaitForMultipleObjects(3, objs, FALSE, 0) == WAIT_OBJECT_0 + 1, "waitany.semaphore", "the signaled semaphore was not picked");
    fid_check(WaitForMultipleObjects(3, objs, TRUE, 50) == WAIT_TIMEOUT, "waitall.timeout", "WaitAll returned with objects unsignaled");
    SetEvent(objs[0]);
    ReleaseSemaphore(objs[1], 1, NULL);
    SetEvent(objs[2]);
    fid_check(WaitForMultipleObjects(3, objs, TRUE, 1000) == WAIT_OBJECT_0, "waitall.signaled", "WaitAll did not return");
    fid_check(WaitForSingleObject(objs[1], 0) == WAIT_TIMEOUT, "waitall.consumed", "WaitAll left the semaphore count");

    done_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    at = CreateThread(NULL, 0, alertable, NULL, 0, NULL);
    Sleep(50);
    for (int i = 0; i < APCS; i++) QueueUserAPC(apc, at, 0);
    Sleep(300);
    SetEvent(done_ev);
    fid_check(WaitForSingleObject(at, TIMEOUT) == WAIT_OBJECT_0, "apc.exit", "the alertable thread did not exit");
    fid_check(apc_count == APCS, "apc.count", "%ld of %d APCs delivered", apc_count, APCS);

    abandon_mtx = CreateMutexW(NULL, FALSE, NULL);
    th = CreateThread(NULL, 0, abandon, NULL, 0, NULL);
    fid_check(WaitForSingleObject(th, TIMEOUT) == WAIT_OBJECT_0, "abandon.thread", "the owning thread did not exit");
    fid_check(WaitForSingleObject(abandon_mtx, TIMEOUT) == WAIT_ABANDONED_0, "abandon.wait", "an abandoned mutex did not report WAIT_ABANDONED");
    fid_check(ReleaseMutex(abandon_mtx), "abandon.release", "the new owner could not release it (%lu)", GetLastError());

    for (int second = 0; second < 2; second++)
    {
        HANDLE set_ev = CreateEventW(NULL, TRUE, TRUE, NULL);

        th = CreateThread(NULL, 0, abandon, NULL, 0, NULL);
        WaitForSingleObject(th, TIMEOUT);
        CloseHandle(th);
        waitall_set[second] = abandon_mtx;
        waitall_set[!second] = set_ev;
        waitall_result = WAIT_FAILED;
        waitall_timeout = 1000;
        waitall_released = -1;
        th = CreateThread(NULL, 0, waitall_abandoned, NULL, 0, NULL);
        fid_check(WaitForSingleObject(th, TIMEOUT) == WAIT_OBJECT_0,
                  second ? "abandon.waitall.second.returns" : "abandon.waitall.first.returns",
                  "WaitAll on an abandoned mutex and a signaled event did not return, not even at its 1000 ms timeout");
        fid_check(waitall_result >= WAIT_ABANDONED_0 && waitall_result < WAIT_ABANDONED_0 + 2,
                  second ? "abandon.waitall.second.abandoned" : "abandon.waitall.first.abandoned",
                  "WaitAll answered %#lx, not WAIT_ABANDONED_0 or WAIT_ABANDONED_0 + 1", (unsigned long)waitall_result);
        fid_check(waitall_released == 1, second ? "abandon.waitall.second.owned" : "abandon.waitall.first.owned",
                  "the thread whose WaitAll answered WAIT_ABANDONED could not release the mutex (%ld)", (long)waitall_released);
        CloseHandle(th);
        CloseHandle(set_ev);
    }

    /* An abandoned mutex with an event nobody sets: the WaitAll times out and takes nothing, so the mutex is still
     * abandoned afterwards. */
    {
        HANDLE unset_ev = CreateEventW(NULL, TRUE, FALSE, NULL);

        th = CreateThread(NULL, 0, abandon, NULL, 0, NULL);
        WaitForSingleObject(th, TIMEOUT);
        CloseHandle(th);
        waitall_set[0] = abandon_mtx;
        waitall_set[1] = unset_ev;
        waitall_result = WAIT_FAILED;
        waitall_timeout = 200;
        th = CreateThread(NULL, 0, waitall_abandoned, NULL, 0, NULL);
        fid_check(WaitForSingleObject(th, TIMEOUT) == WAIT_OBJECT_0, "abandon.waitall.unset.returns",
                  "WaitAll on an abandoned mutex and an unset event did not return, not even at its 200 ms timeout");
        fid_check(waitall_result == WAIT_TIMEOUT, "abandon.waitall.unset.timeout",
                  "WaitAll answered %#lx, not WAIT_TIMEOUT", (unsigned long)waitall_result);
        fid_check(WaitForSingleObject(abandon_mtx, 0) == WAIT_ABANDONED_0, "abandon.waitall.unset.untouched",
                  "the mutex was not abandoned any more after a WaitAll that timed out");
        ReleaseMutex(abandon_mtx);
        CloseHandle(th);
        CloseHandle(unset_ev);
    }

    return fid_summary();
}
