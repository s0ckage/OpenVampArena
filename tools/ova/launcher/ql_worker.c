/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ql_worker.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <wchar.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

enum { PATH_CAPACITY = 1024 };

static int JoinPath(char *output, size_t size, const char *root, const char *leaf)
{
    int count = snprintf(output, size, "%s/%s", root, leaf);
    return count >= 0 && (size_t)count < size;
}

static int AbsolutePath(const char *path)
{
#ifdef _WIN32
    return path && strlen(path) >= 3 &&
        ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z')) &&
        path[1] == ':' && (path[2] == '/' || path[2] == '\\');
#else
    return path && path[0] == '/';
#endif
}

#ifdef _WIN32
static int WidePath(const char *path, wchar_t *output)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, output, PATH_CAPACITY) > 0;
}
#endif

static int CachePath(char *output, size_t capacity)
{
#ifdef _WIN32
    static const wchar_t suffix[] = L"\\OpenVampArena\\Cache\\QuakeLive";
    wchar_t path[PATH_CAPACITY];
    DWORD length = GetEnvironmentVariableW(L"APPDATA", path, PATH_CAPACITY);
    if (length < 3 || length >= PATH_CAPACITY - sizeof(suffix) / sizeof(suffix[0]) ||
        path[1] != L':' || (path[2] != L'\\' && path[2] != L'/'))
        return 0;
    memcpy(path + length, suffix, sizeof(suffix));
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, output,
        (int)capacity, NULL, NULL) > 0;
#else
    const char *root = getenv("XDG_CACHE_HOME");
    const char *leaf = "openvamparena/quake-live";
    if (!AbsolutePath(root)) {
        root = getenv("HOME");
        leaf = ".cache/openvamparena/quake-live";
    }
    return AbsolutePath(root) && JoinPath(output, capacity, root, leaf);
#endif
}

static int RandomNonce(char nonce[17])
{
    static const char hex[] = "0123456789abcdef";
    unsigned char bytes[8];
#ifdef _WIN32
    HCRYPTPROV provider;
    if (!CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        return 0;
    BOOL ok = CryptGenRandom(provider, sizeof(bytes), bytes);
    CryptReleaseContext(provider, 0);
    if (!ok)
        return 0;
#else
    int input = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    size_t offset = 0;
    if (input < 0)
        return 0;
    while (offset < sizeof(bytes)) {
        ssize_t count = read(input, bytes + offset, sizeof(bytes) - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            break;
        offset += (size_t)count;
    }
    close(input);
    if (offset != sizeof(bytes))
        return 0;
#endif
    for (size_t i = 0; i < sizeof(bytes); ++i) {
        nonce[2*i] = hex[bytes[i] >> 4];
        nonce[2*i+1] = hex[bytes[i] & 15];
    }
    nonce[16] = '\0';
    return 1;
}

#ifdef _WIN32
/* Paths cannot contain a quote. Double trailing slashes before our closing quote. */
static int AppendArgument(wchar_t *line, size_t capacity, const char *argument)
{
    wchar_t value[PATH_CAPACITY];
    if (!WidePath(argument, value) || wcschr(value, L'"'))
        return 0;
    size_t end = wcslen(line), length = wcslen(value), trailing = 0;
    while (trailing < length && value[length - trailing - 1] == L'\\')
        ++trailing;
    if (end + length + trailing + 4 > capacity)
        return 0;
    if (end)
        line[end++] = L' ';
    line[end++] = L'"';
    memcpy(line + end, value, length * sizeof(value[0]));
    end += length;
    for (size_t i = 0; i < trailing; ++i)
        line[end++] = L'\\';
    line[end++] = L'"';
    line[end] = L'\0';
    return 1;
}
#endif

static int StartProcess(ovaQLWorker_t *worker, char **arguments, int engine)
{
#ifdef _WIN32
    wchar_t executable[PATH_CAPACITY], line[32767] = {0};
    PROCESS_INFORMATION process = {0};
    STARTUPINFOW startup = {0};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    if (!WidePath(arguments[0], executable))
        return 0;
    for (int i = 0; arguments[i]; ++i) {
        if (engine && i) {
            const size_t end = wcslen(line), remaining = sizeof(line) / sizeof(line[0]) - end;
            if (remaining < 3 || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                    arguments[i], -1, line + end + 1, (int)remaining - 1))
                return 0;
            line[end] = L' ';
        } else if (!AppendArgument(line, sizeof(line) / sizeof(line[0]), arguments[i]))
            return 0;
    }

    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (!job)
        return 0;
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !CreateProcessW(executable, line, NULL, NULL, FALSE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &startup, &process)) {
        CloseHandle(job);
        return 0;
    }
    if (!AssignProcessToJobObject(job, process.hProcess) || ResumeThread(process.hThread) == (DWORD)-1) {
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        CloseHandle(job);
        return 0;
    }
    CloseHandle(process.hThread);
    worker->process = (uintptr_t)process.hProcess;
    worker->job = (uintptr_t)job;
#else
    pid_t pid;
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attrs;
    if (posix_spawn_file_actions_init(&actions))
        return 0;
    if (posix_spawnattr_init(&attrs)) {
        posix_spawn_file_actions_destroy(&actions);
        return 0;
    }
    int result = posix_spawnattr_setflags(&attrs, POSIX_SPAWN_SETPGROUP);
    if (!result) result = posix_spawnattr_setpgroup(&attrs, 0);
    if (!result) result = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    if (!result) result = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    if (!result) {
        result = posix_spawn(&pid, arguments[0], &actions, &attrs, arguments, environ);
        if (result == ENOENT && !engine) {
            arguments[0] = "python3";
            result = posix_spawnp(&pid, arguments[0], &actions, &attrs, arguments, environ);
        }
    }
    posix_spawnattr_destroy(&attrs);
    posix_spawn_file_actions_destroy(&actions);
    if (result)
        return 0;
    worker->process = (uintptr_t)pid;
#endif
    return 1;
}

static int PreparationPython(const char *packageRoot,char python[PATH_CAPACITY])
{
#ifdef _WIN32
    return JoinPath(python,PATH_CAPACITY,packageRoot,"runtime/python/python.exe");
#else
    (void)packageRoot;
    return snprintf(python,PATH_CAPACITY,"%s","/usr/bin/python3")>0;
#endif
}

int OVA_EditorStart(ovaQLWorker_t *worker,const char *packageRoot,const char *profileDir,
                    const char *profile,const char *page,const char *preset,const char *renderer,
                    const char *installation,const char *receipt,const char *language)
{
    char script[PATH_CAPACITY],python[PATH_CAPACITY];
    ovaQLWorker_t next={0};
    char *arguments[]={python,"-I","-B",script,(char *)packageRoot,(char *)profileDir,
                       (char *)profile,(char *)page,(char *)preset,(char *)renderer,(char *)language,(char *)installation,(char *)receipt,NULL};
    if (worker->process || !AbsolutePath(packageRoot) || !AbsolutePath(profileDir) ||
        (installation && (!AbsolutePath(installation) || !receipt || (strcmp(receipt,"base") && strcmp(receipt,"full")))) ||
        !PreparationPython(packageRoot,python) ||
        !JoinPath(script,sizeof(script),packageRoot,"runtime/desktop_editor.py"))
        return 0;
    next.verifyOnly=1;
    if (!StartProcess(&next,arguments,0)) return 0;
    *worker=next;
    return 1;
}

int OVA_PortableProfileCopyStart(ovaQLWorker_t *worker,const char *packageRoot,
                                const char *source,const char *destination)
{
    char script[PATH_CAPACITY],python[PATH_CAPACITY];
    if (worker->process || !AbsolutePath(packageRoot) || !AbsolutePath(source) ||
        !AbsolutePath(destination) || !PreparationPython(packageRoot,python) ||
        !JoinPath(script,sizeof(script),packageRoot,"runtime/copy_legacy_profile.py"))
        return 0;

    ovaQLWorker_t next={0};
    next.verifyOnly=1;
    char *arguments[]={python,"-I","-B",script,(char *)source,(char *)destination,"--portable-layout",NULL};
    if (!StartProcess(&next,arguments,0))
        return 0;
    *worker=next;
    return 1;
}

static int QuoteConfigPath(char *output,size_t size,const char *path)
{
    if (!AbsolutePath(path) || strpbrk(path,"\"\r\n"))
        return 0;
    const int written = snprintf(output,size,"\"%s\"",path);
    return written >= 0 && (size_t)written < size;
}

int OVA_QLConfigImportStart(ovaQLWorker_t *worker,const char *packageRoot,
                            const char *installation,const char *portableProfile,const char *source,const char *renderer)
{
    char executable[PATH_CAPACITY], base[PATH_CAPACITY+2], ql[PATH_CAPACITY+2], home[PATH_CAPACITY+2], config[PATH_CAPACITY+2];
#ifdef _WIN32
    const char *relative = "bin/openvamparena.x64.exe";
#else
    const char *relative = "bin/openvamparena.x64";
#endif
    if (worker->process || !JoinPath(executable,sizeof(executable),packageRoot,relative) ||
        !QuoteConfigPath(base,sizeof(base),packageRoot) ||
        (installation && !QuoteConfigPath(ql,sizeof(ql),installation)) ||
        (portableProfile && !QuoteConfigPath(home,sizeof(home),portableProfile)) ||
        (source && !QuoteConfigPath(config,sizeof(config),source)))
        return 0;
    char *arguments[32] = {executable,"+set","ova_launcherConfigImport","1",
                         "+set","fs_basepath",base};
    int count = 7;
    arguments[count++] = "+set";
    arguments[count++] = "cl_renderer";
    arguments[count++] = (char *)renderer;
    if (installation) {
        arguments[count++] = "+set";
        arguments[count++] = "fs_qlPath";
        arguments[count++] = ql;
    }
    if (source) {
        arguments[count++] = "+set";
        arguments[count++] = "ova_launcherConfigSource";
        arguments[count++] = config;
    }
    if (portableProfile) {
        static char *const paths[] = {"fs_homepath","fs_homeconfigpath","fs_homedatapath","fs_homestatepath"};
        for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
            arguments[count++] = "+set";
            arguments[count++] = paths[i];
            arguments[count++] = home;
        }
    }
    arguments[count] = NULL;
    ovaQLWorker_t next = {0};
    next.verifyOnly = 1;
    if (!StartProcess(&next,arguments,1))
        return 0;
    *worker = next;
    return 1;
}

int OVA_QLWorkerStart(ovaQLWorker_t *worker, const char *packageRoot, const char *installation,
    const char *legacyMapDirectory, int verifyOnly)
{
    char script[PATH_CAPACITY],cache[PATH_CAPACITY],python[PATH_CAPACITY];
    if (worker->process || !AbsolutePath(packageRoot) || !AbsolutePath(installation) ||
        !PreparationPython(packageRoot,python) ||
        (legacyMapDirectory && !AbsolutePath(legacyMapDirectory)) ||
        !JoinPath(script, sizeof(script), packageRoot, "runtime/local-assets/prepare_local_assets.py") ||
        !CachePath(cache, sizeof(cache)))
        return 0;

    ovaQLWorker_t next = {0};
    if (!JoinPath(next.progressPath, sizeof(next.progressPath), cache, "progress") ||
        !RandomNonce(next.nonce))
        return 0;
    next.verifyOnly = verifyOnly;
    char *arguments[11] = {python, "-I", "-B", script, (char *)installation, cache, next.nonce};
    int count = 7;
    if (verifyOnly)
        arguments[count++] = "--verify-only";
    if (legacyMapDirectory) {
        arguments[count++] = "--legacy-map-directory";
        arguments[count++] = (char *)legacyMapDirectory;
    }
    arguments[count] = NULL;
    if (!StartProcess(&next, arguments,0))
        return 0;
    *worker = next;
    return 1;
}

static void ReadProgress(ovaQLWorker_t *worker)
{
    char line[128], nonce[17], asset[48], extra;
    int stage, done, total;
#ifdef _WIN32
    wchar_t path[PATH_CAPACITY];
    if (!WidePath(worker->progressPath, path))
        return;
    HANDLE status = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (status == INVALID_HANDLE_VALUE)
        return;
    DWORD bytes = 0;
    BOOL read = ReadFile(status, line, sizeof(line) - 1, &bytes, NULL);
    CloseHandle(status);
    if (!read || bytes == 0)
        return;
    line[bytes] = '\0';
#else
    FILE *status = fopen(worker->progressPath, "rb");
    if (!status)
        return;
    const int read = fgets(line, sizeof(line), status) != NULL;
    fclose(status);
    if (!read)
        return;
#endif
    if (strchr(line, '\n') &&
        sscanf(line, "%16[0-9a-f] %2d %4d %4d %47[a-z0-9_-] %c", nonce, &stage, &done, &total, asset, &extra) == 5 &&
        !strcmp(nonce, worker->nonce) && stage >= 2 && stage <= 9 &&
        done >= worker->done && done <= total && total <= 4096 && (!worker->total || worker->total == total)) {
        worker->stage = stage;
        worker->done = done;
        worker->total = total;
        strcpy(worker->asset, !strcmp(asset, "-") ? "" : asset);
    }
}

ovaQLWorkerResult_t OVA_QLWorkerPoll(ovaQLWorker_t *worker)
{
    int exitCode = 1;
    if (!worker->process)
        return OVA_QL_WORKER_IDLE;
    if (!worker->verifyOnly && !worker->canceled)
        ReadProgress(worker);
#ifdef _WIN32
    HANDLE process = (HANDLE)worker->process;
    DWORD status = WaitForSingleObject(process, 0), result;
    if (status == WAIT_TIMEOUT)
        return OVA_QL_WORKER_RUNNING;
    if (status == WAIT_OBJECT_0 && GetExitCodeProcess(process, &result))
        exitCode = (int)result;
    if (worker->job)
        CloseHandle((HANDLE)worker->job);
    CloseHandle(process);
#else
    int status;
    pid_t ended = waitpid((pid_t)worker->process, &status, WNOHANG);
    if (!ended || (ended < 0 && errno == EINTR))
        return OVA_QL_WORKER_RUNNING;
    if (ended > 0 && WIFEXITED(status))
        exitCode = WEXITSTATUS(status);
#endif
    worker->process = worker->job = 0;
    if (worker->canceled)
        return OVA_QL_WORKER_CANCELED;
    /* Read the final marker again in case the worker published it just before exit. */
    if (!worker->verifyOnly)
        ReadProgress(worker);
    if (exitCode == 0) return OVA_QL_WORKER_READY;
    if (exitCode == 4) return OVA_QL_WORKER_BASE_READY;
    if (exitCode == 3) return OVA_QL_WORKER_NEEDS_SETUP;
    return OVA_QL_WORKER_FAILED;
}

void OVA_QLWorkerCancel(ovaQLWorker_t *worker)
{
    if (!worker->process || worker->canceled)
        return;
    worker->canceled = 1;
#ifdef _WIN32
    CloseHandle((HANDLE)worker->job);
    worker->job = 0;
#else
    kill(-(pid_t)worker->process, SIGKILL);
#endif
}
