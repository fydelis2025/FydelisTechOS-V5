/* fydb_cliente.c — cliente de linha de comando do FYDB (Linux/Windows).
 * Uso: fydb_cliente [porta] [comando...]   ex.: fydb_cliente 48291 INSERIR "ola"
 * Sem comando: modo interativo (digite SAIR para sair). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET fyd_socket_t;
#define fyd_fechar_socket closesocket
#else
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
typedef int fyd_socket_t;
#define fyd_fechar_socket close
#endif

static fyd_socket_t fyd_conectar(int fyd_porta) {
#ifdef _WIN32
    WSADATA fyd_wsa;
    WSAStartup(MAKEWORD(2, 2), &fyd_wsa);
#endif
    fyd_socket_t fyd_s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in fyd_end;
    memset(&fyd_end, 0, sizeof fyd_end);
    fyd_end.sin_family = AF_INET;
    fyd_end.sin_port = htons((unsigned short)fyd_porta);
    fyd_end.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fyd_s, (struct sockaddr *)&fyd_end, sizeof fyd_end) != 0) {
        fprintf(stderr, "nao conectou em 127.0.0.1:%d (server rodando?)\n", fyd_porta);
        exit(1);
    }
    return fyd_s;
}

static void fyd_comando(fyd_socket_t fyd_s, const char *fyd_linha) {
    char fyd_envio[4096];
    snprintf(fyd_envio, sizeof fyd_envio, "%s\n", fyd_linha);
    send(fyd_s, fyd_envio, (int)strlen(fyd_envio), 0);
    /* lê até linha OK/ERRO (LISTAR manda REG antes) */
    char fyd_buf[8192];
    size_t fyd_usado = 0;
    for (;;) {
        int fyd_n = (int)recv(fyd_s, fyd_buf + fyd_usado,
                              (int)(sizeof fyd_buf - 1 - fyd_usado), 0);
        if (fyd_n <= 0) return;
        fyd_usado += (size_t)fyd_n;
        fyd_buf[fyd_usado] = '\0';
        if (strstr(fyd_buf, "\nOK") || strncmp(fyd_buf, "OK", 2) == 0 ||
            strstr(fyd_buf, "\nERRO") || strncmp(fyd_buf, "ERRO", 4) == 0) {
            if (fyd_buf[fyd_usado - 1] == '\n') break;
        }
    }
    fputs(fyd_buf, stdout);
}

int main(int fyd_argc, char **fyd_argv) {
    int fyd_porta = 48291;
    int fyd_inicio = 1;
    if (fyd_argc > 1 && fyd_argv[1][0] >= '0' && fyd_argv[1][0] <= '9') {
        fyd_porta = atoi(fyd_argv[1]);
        fyd_inicio = 2;
    }
    fyd_socket_t fyd_s = fyd_conectar(fyd_porta);
    if (fyd_argc > fyd_inicio) {
        char fyd_linha[4096] = "";
        for (int fyd_i = fyd_inicio; fyd_i < fyd_argc; fyd_i++) {
            if (fyd_i > fyd_inicio) strncat(fyd_linha, " ", sizeof fyd_linha - strlen(fyd_linha) - 1);
            strncat(fyd_linha, fyd_argv[fyd_i], sizeof fyd_linha - strlen(fyd_linha) - 1);
        }
        fyd_comando(fyd_s, fyd_linha);
    } else {
        char fyd_linha[4096];
        printf("FYDB cliente Fase 2 — PING CONECTAR INFO BANCOS_LISTAR BANCO_CRIAR BANCO_ABRIR TABELAS_LISTAR TABELA_CRIAR REGISTRO_LISTAR VIEW_ABRIR CONSULTA LISTAR INSERIR SAIR\n");
        for (;;) {
            printf("fydb> ");
            fflush(stdout);
            if (!fgets(fyd_linha, sizeof fyd_linha, stdin)) break;
            fyd_linha[strcspn(fyd_linha, "\r\n")] = '\0';
            if (!fyd_linha[0]) continue;
            fyd_comando(fyd_s, fyd_linha);
            if (strcmp(fyd_linha, "SAIR") == 0) break;
        }
    }
    fyd_fechar_socket(fyd_s);
    return 0;
}
