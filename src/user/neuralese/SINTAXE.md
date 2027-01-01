# Sintaxe da Neuralese 3.0

Autoria: Adiel Santos Fontes. Esta sintaxe é a que o interpretador 3.0 realmente executa e testa.

## Canal e conversa vetorial

```neuralese
canal canal_hello {
  protocolo: "NRL1"
  modo: 0x01
  pesos: [1.0, 0.5, 0.25]
}
vec msg = embed("Hello, World!")
vec foco = vec([1.0, 1.0, 0.5])
vec sinal = hadamard(msg, foco)
frame quadro = pack(canal_hello, sinal, foco)
resposta resp = send_recv(IA_A -> IA_B, quadro)
return decode(sinal, resp)
```

`wire`, `protocol`, `mode` e `weights` continuam aceitos para compatibilidade. Modos: `0x01` propor, `0x02` criticar, `0x03` comprimir, `0x04` verificar alinhamento. Vetor tem até 8 números.

## Tipos e mostrar

```neuralese
texto nome = "Adiel"
numero total = 2 + 3
booleano pronto = verdadeiro
mostrar juntar(nome, " ", total, " ", pronto)
mostrar tipo(nome)
```

Tipos: `texto`, `numero`, `booleano`, `vetor`/`vec`, `canal`/`wire`, `frame`, `resposta`. Atribuição usa `=`; também funcionam `+=` e `-=` para variável já declarada.

Operadores: `+`, `-`, `*`, `/`, `%`, `==`, `!=`, `<`, `<=`, `>`, `>=`, `e`, `ou`, `nao`. Texto com `+` junta valores. Vetor aceita `vetor + vetor`, `vetor - vetor` e `numero * vetor`.

## Decisão e repetição

```neuralese
se total >= 5 {
  mostrar "bom"
} senao {
  mostrar "revisar"
}
repita i de 1 ate 3 {
  mostrar i
}
repita 2 vezes {
  mostrar "oi"
}
numero contador = 0
enquanto contador < 2 {
  contador = contador + 1
}
```

## Função

```neuralese
funcao dobro(numero) {
  retornar numero * 2
}
mostrar dobro(21)
```

Parâmetro e variável local não vazam para fora da função. A função enxerga variáveis globais e pode chamar outra função; recursão tem limite de segurança.

## Módulo

```neuralese
importar "modulo_saudacao.nrl"
mostrar saudar("Adiel")
```

Caminho relativo seguro dentro da pasta do projeto, terminando em `.nrl`, sem `..`. Importar o mesmo módulo duas vezes executa uma vez; círculo de importação é erro com linha e sugestão.

## Memória local

```neuralese
guardar_memoria("projeto", "FydelisTechOS")
texto projeto = lembrar_memoria("projeto")
mostrar projeto
```

Guarda em `.neuralese-memoria.txt` na pasta do programa. Chave vazia ou inexistente devolve texto vazio ao lembrar. Integração com fydb é próximo nível documentado, ainda não pronta.

## Biblioteca padrão

Texto: `maiusculas`, `minusculas`, `tamanho`, `contem`, `juntar`.
Matemática: `raiz`, `potencia`, `absoluto`, `arredondar`, `minimo`, `maximo`.
Tempo: `hoje`, `agora`.
Arquivo seguro: `ler_arquivo`, `escrever_arquivo`, só caminho relativo dentro da pasta do projeto.
Vetor: `embed`, `vec`/`vetor`, `hadamard`, `similaridade`/`alinhamento`, `pack`, `send_recv`, `decode`.

## Comentários e erros

```neuralese
# comentário
// também funciona
```

Erro de sintaxe, tipo, módulo ou execução mostra linha e sugestão em português.
