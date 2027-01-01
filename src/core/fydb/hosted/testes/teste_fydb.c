/* teste_fydb.c — testes automatizados do núcleo FYDB (Assembly real).
 * Compila com o fydb.asm + fs_posix.c + fydperm.c + fyd_journal.c. */
#include "../src/fydb.h"
#include "../src/fyd_journal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#define FYD_ABRIR(p) _open(p, _O_RDWR | _O_CREAT | _O_BINARY, 0600)
#define FYD_FECHAR _close
#else
#include <unistd.h>
#include <fcntl.h>
#define FYD_ABRIR(p) open(p, O_RDWR | O_CREAT, 0600)
#define FYD_FECHAR close
#endif

static int fyd_total = 0, fyd_falhas = 0;
#define FYD_TESTE(nome, cond) do { \
    fyd_total++; \
    if (cond) printf("  ok  %s\n", nome); \
    else { fyd_falhas++; printf("FALHA %s (linha %d)\n", nome, __LINE__); } \
} while (0)

static void fyd_registro(char *fyd_dest, int fyd_tam, const char *fyd_texto) {
    memset(fyd_dest, 0, (size_t)fyd_tam);
    snprintf(fyd_dest, (size_t)fyd_tam, "%s", fyd_texto);
}

int main(void) {
    const char *fyd_caminho = "teste_banco.fydb";
    remove(fyd_caminho);
    remove("teste_banco.fydb.journal");
    char fyd_reg[64], fyd_lido[64];

    printf("== criar / inserir / ler / buscar ==\n");
    int fyd_fd = FYD_ABRIR(fyd_caminho);
    FYD_TESTE("abrir arquivo", fyd_fd >= 0);
    fydb_definir_credenciais(1000, 1000);
    FYD_TESTE("init cria banco novo", fydb_init(fyd_fd, 64, 4) == FYDB_OK);
    FYD_TESTE("contar vazio = 0", fydb_contar(fyd_fd) == 0);
    FYD_TESTE("capacidade = 4", fydb_capacidade(fyd_fd) == 4);

    fyd_registro(fyd_reg, 64, "Adiel Santos Fontes");
    FYD_TESTE("inserir 1 -> indice 0", fydb_inserir(fyd_fd, fyd_reg) == 0);
    fyd_registro(fyd_reg, 64, "FydelisTechOS");
    FYD_TESTE("inserir 2 -> indice 1", fydb_inserir(fyd_fd, fyd_reg) == 1);
    fyd_registro(fyd_reg, 64, "Guard firewall");
    FYD_TESTE("inserir 3 -> indice 2", fydb_inserir(fyd_fd, fyd_reg) == 2);
    FYD_TESTE("contar = 3", fydb_contar(fyd_fd) == 3);

    memset(fyd_lido, 0, sizeof fyd_lido);
    FYD_TESTE("ler indice 1", fydb_ler(fyd_fd, 1, fyd_lido) == FYDB_OK &&
              strcmp(fyd_lido, "FydelisTechOS") == 0);
    FYD_TESTE("buscar prefixo Guard -> 2", fydb_buscar(fyd_fd, "Guard", 0, 5) == 2);
    FYD_TESTE("buscar inexistente -> -2", fydb_buscar(fyd_fd, "Nada", 0, 4) == FYDB_NAO_ENCONTRADO);
    FYD_TESTE("ler indice fora -> -4", fydb_ler(fyd_fd, 99, fyd_lido) == FYDB_ERRO_PARAM);
    FYD_TESTE("ler indice negativo -> -4", fydb_ler(fyd_fd, -1, fyd_lido) == FYDB_ERRO_PARAM);
    FYD_TESTE("buscar campo fora do registro -> -4",
              fydb_buscar(fyd_fd, "x", 60, 10) == FYDB_ERRO_PARAM);
    FYD_TESTE("inserir NULL -> -4", fydb_inserir(fyd_fd, NULL) == FYDB_ERRO_PARAM);

    printf("== remover / reutilizar slot / banco cheio ==\n");
    FYD_TESTE("remover indice 1", fydb_remover(fyd_fd, 1) == FYDB_OK);
    FYD_TESTE("contar = 2", fydb_contar(fyd_fd) == 2);
    FYD_TESTE("ler removido -> -2", fydb_ler(fyd_fd, 1, fyd_lido) == FYDB_NAO_ENCONTRADO);
    FYD_TESTE("remover de novo -> -2", fydb_remover(fyd_fd, 1) == FYDB_NAO_ENCONTRADO);
    fyd_registro(fyd_reg, 64, "Neuralese");
    FYD_TESTE("inserir reutiliza slot 1", fydb_inserir(fyd_fd, fyd_reg) == 1);
    fyd_registro(fyd_reg, 64, "RealsoftOS");
    FYD_TESTE("inserir 4o registro -> 3", fydb_inserir(fyd_fd, fyd_reg) == 3);
    fyd_registro(fyd_reg, 64, "Estoura");
    FYD_TESTE("banco cheio -> -3", fydb_inserir(fyd_fd, fyd_reg) == FYDB_CHEIO);
    FYD_TESTE("escrever por cima nao muda contagem",
              fydb_escrever(fyd_fd, 0, fyd_reg) == FYDB_OK && fydb_contar(fyd_fd) == 4);

    printf("== permissoes FydPerm ==\n");
    fydb_definir_credenciais(2000, 2000); /* outro usuario, modo 0600 */
    FYD_TESTE("outro usuario nao le -> -5", fydb_ler(fyd_fd, 0, fyd_lido) == FYDB_ERRO_PERM);
    FYD_TESTE("outro usuario nao insere -> -5", fydb_inserir(fyd_fd, fyd_reg) == FYDB_ERRO_PERM);
    FYD_TESTE("outro usuario nao conta -> -5", fydb_contar(fyd_fd) == FYDB_ERRO_PERM);
    fydb_definir_credenciais(1000, 1000);
    FYD_TESTE("dono volta a ler", fydb_ler(fyd_fd, 0, fyd_lido) == FYDB_OK);

    printf("== reabrir / parametros divergentes ==\n");
    FYD_TESTE("sincronizar", fydb_sincronizar(fyd_fd) == FYDB_OK);
    FYD_FECHAR(fyd_fd);
    fyd_fd = FYD_ABRIR(fyd_caminho);
    FYD_TESTE("reabrir banco existente", fydb_init(fyd_fd, 64, 4) == FYDB_OK);
    FYD_TESTE("dados sobrevivem a reabertura", fydb_contar(fyd_fd) == 4 &&
              fydb_buscar(fyd_fd, "Neuralese", 0, 9) == 1);
    FYD_TESTE("tam_registro divergente -> -4", fydb_init(fyd_fd, 32, 4) == FYDB_ERRO_PARAM);
    FYD_TESTE("capacidade divergente -> -4", fydb_init(fyd_fd, 64, 8) == FYDB_ERRO_PARAM);
    FYD_FECHAR(fyd_fd);

    printf("== arquivo que nao e FYDB nao e destruido ==\n");
    FILE *fyd_f = fopen("teste_lixo.bin", "wb");
    for (int fyd_i = 0; fyd_i < 256; fyd_i++) fputc('X', fyd_f);
    fclose(fyd_f);
    int fyd_fd2 = FYD_ABRIR("teste_lixo.bin");
    FYD_TESTE("init em arquivo estranho -> erro", fydb_init(fyd_fd2, 64, 4) != FYDB_OK);
    FYD_FECHAR(fyd_fd2);
    fyd_f = fopen("teste_lixo.bin", "rb");
    FYD_TESTE("arquivo estranho intacto", fgetc(fyd_f) == 'X');
    fclose(fyd_f);
    remove("teste_lixo.bin");

    printf("== CRC32 do cabecalho detecta corrupcao ==\n");
    fyd_f = fopen(fyd_caminho, "r+b");
    fseek(fyd_f, 12, SEEK_SET); /* qtd_atual */
    fputc(99, fyd_f);
    fclose(fyd_f);
    fyd_fd = FYD_ABRIR(fyd_caminho);
    FYD_TESTE("cabecalho adulterado -> erro (CRC)", fydb_init(fyd_fd, 64, 4) != FYDB_OK);
    FYD_FECHAR(fyd_fd);

    printf("== journal desfaz operacao nao confirmada ==\n");
    remove(fyd_caminho);
    fyd_fd = FYD_ABRIR(fyd_caminho);
    fydb_definir_credenciais(1000, 1000);
    FYD_TESTE("recriar banco", fydb_init(fyd_fd, 64, 4) == FYDB_OK);
    fyd_registro(fyd_reg, 64, "Confirmado");
    FYD_TESTE("inserir confirmado", fydb_inserir(fyd_fd, fyd_reg) == 0);
    FYD_FECHAR(fyd_fd);
    FYD_TESTE("journal iniciar", fyd_journal_iniciar(fyd_caminho) == 0);
    /* simula queda no meio: corrompe o banco sem concluir o journal */
    fyd_f = fopen(fyd_caminho, "r+b");
    fseek(fyd_f, 64, SEEK_SET);
    for (int fyd_i = 0; fyd_i < 65; fyd_i++) fputc(0xFF, fyd_f);
    fclose(fyd_f);
    FYD_TESTE("journal recuperar restaura", fyd_journal_recuperar(fyd_caminho) == 1);
    fyd_fd = FYD_ABRIR(fyd_caminho);
    FYD_TESTE("banco integro apos recuperacao",
              fydb_init(fyd_fd, 64, 4) == FYDB_OK && fydb_contar(fyd_fd) == 1 &&
              fydb_buscar(fyd_fd, "Confirmado", 0, 10) == 0);
    FYD_TESTE("sem journal -> recuperar = 0", fyd_journal_recuperar(fyd_caminho) == 0);
    FYD_FECHAR(fyd_fd);
    remove(fyd_caminho);

    printf("\n%d testes, %d falhas\n", fyd_total, fyd_falhas);
    return fyd_falhas ? 1 : 0;
}
