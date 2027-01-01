# Próximo nível da Neuralese

Ordem recomendada, sem apressar o lançamento nativo com o FydelisTechOS V5, previsto para maio/junho de 2027 sem garantia de data.

## Já entrou na 3.0

Tipos claros, decisão, repetição, funções, módulos locais, memória em arquivo simples, biblioteca padrão mínima e trace HTML local.

## 1. Vetor de verdade

- Dimensão configurável além de 8.
- `embed` ligado a modelo local quando existir, mantendo modo determinístico para teste.
- Normalização, similaridade e máscara com testes numéricos maiores.

## 2. Protocolo NRL2

- Frame binário versionado, sem `INTENT:` legível por padrão.
- CRC/assinatura, limite de tamanho e rejeição de frame adulterado.
- Modos propor/criticar/comprimir/verificar com comportamento próprio.

## 3. fydb e FydelisTechOS

- Guardar contexto/vetor no fydb com tabela própria, busca por similaridade e auditoria.
- Migrar `.neuralese-memoria.txt` local para o fydb sem perder contexto.
- Serviço nativo da V5 por canal local autenticado.
- Proposta de IA só vira ação com teste, auditoria, aprovação e rollback.

## 4. Linguagem e ferramentas

- Listas, registros e tipos avançados.
- Pacotes com manifesto, versão e importação controlada.
- Depurador/trace visual interativo.
- Formatador, exemplos oficiais e suíte de conformidade.
- Instalador e binário provados no Linux de Adiel antes de qualquer lançamento.
