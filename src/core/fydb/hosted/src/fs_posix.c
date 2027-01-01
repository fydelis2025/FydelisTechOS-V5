/* fs_posix.c — camada fs_* sobre POSIX (Linux) e CRT (Windows/MinGW).
 * O Assembly espera leitura/escrita EXATAS; read()/write() podem
 * transferir menos bytes, então aqui repetimos até completar ou dar erro. */
#include "fydb.h"
#include <errno.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#endif

FYD_ABI long fs_lseek(int fyd_fd, long fyd_offset, int fyd_origem) {
#ifdef _WIN32
    return (long)_lseek(fyd_fd, fyd_offset, fyd_origem);
#else
    return (long)lseek(fyd_fd, (off_t)fyd_offset, fyd_origem);
#endif
}

FYD_ABI long fs_ler(int fyd_fd, void *fyd_buf, size_t fyd_tam) {
    size_t fyd_total = 0;
    while (fyd_total < fyd_tam) {
#ifdef _WIN32
        int fyd_n = _read(fyd_fd, (char *)fyd_buf + fyd_total,
                          (unsigned)(fyd_tam - fyd_total));
#else
        ssize_t fyd_n = read(fyd_fd, (char *)fyd_buf + fyd_total, fyd_tam - fyd_total);
#endif
        if (fyd_n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (fyd_n == 0) break; /* EOF: devolve o que leu (Assembly detecta curto) */
        fyd_total += (size_t)fyd_n;
    }
    return (long)fyd_total;
}

FYD_ABI long fs_escrever(int fyd_fd, const void *fyd_buf, size_t fyd_tam) {
    size_t fyd_total = 0;
    while (fyd_total < fyd_tam) {
#ifdef _WIN32
        int fyd_n = _write(fyd_fd, (const char *)fyd_buf + fyd_total,
                           (unsigned)(fyd_tam - fyd_total));
#else
        ssize_t fyd_n = write(fyd_fd, (const char *)fyd_buf + fyd_total, fyd_tam - fyd_total);
#endif
        if (fyd_n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (fyd_n == 0) return -1;
        fyd_total += (size_t)fyd_n;
    }
    return (long)fyd_total;
}

FYD_ABI long fs_fechar(int fyd_fd) {
#ifdef _WIN32
    return _close(fyd_fd);
#else
    return close(fyd_fd);
#endif
}

FYD_ABI long fs_fsync(int fyd_fd) {
#ifdef _WIN32
    return _commit(fyd_fd);
#else
    return fsync(fyd_fd);
#endif
}
