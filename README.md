# Aplicação Distribuída baseada em Building Blocks

Este projeto implementa uma aplicação distribuída em C++ para a disciplina **INE5418 - Computação Distribuída** da UFSC. A proposta é simular uma corrida de patinação entre múltiplos nodos, explorando conceitos clássicos de sistemas distribuídos como **eleição de líder**, **replicação de estado**, **snapshot**, coordenação entre processos e tolerância a falhas.

## Visão geral

Cada nodo executa a mesma aplicação e participa da coordenação da corrida por meio de troca de mensagens. O sistema foi estruturado para manter o estado distribuído sincronizado entre os participantes, eleger um líder determinístico e permitir a recuperação da coordenação quando ocorre falha do líder.

A aplicação foi organizada em building blocks, com destaque para:

- **Eleição de líder**: define qual nodo assume a coordenação do sistema.
- **Replicação de estado**: mantém os seguidores atualizados com o andamento da corrida.
- **Snapshot**: registra o estado global em pontos específicos da execução.
- **Coordenação da corrida**: inicia, monitora e encerra a simulação de forma distribuída.

## Arquitetura

A arquitetura do projeto é composta pelos seguintes módulos principais:

- `TcpTransport`, responsável pela comunicação entre os nodos.
- Camada de `Message`, que encapsula os tipos de eventos trocados.
- `RaceState`, que concentra o estado distribuído da aplicação.
- `node_runtime`, que reúne as rotinas de descoberta, eleição, replicação, snapshot e desligamento coordenado.

Os pontos de entrada são separados por cenário:

- `main.cpp`: cenário normal de execução.
- `main_demo_failure.cpp`: cenário de demonstração com falha controlada do líder [file:1716][file:1720].

## Como funciona

A execução começa com a descoberta dos nodos por meio de mensagens `HELLO`. Em seguida, o sistema realiza a eleição do líder com base em critérios determinísticos, usando principalmente a posição do nodo na pista e, em caso de empate, metadados de inicialização.

Depois da eleição, o líder envia mensagens de coordenação, inicia a corrida e passa a replicar o estado para os demais nodos. Durante a execução, snapshots são emitidos para registrar o estado global em momentos específicos. Se o líder deixa de responder, os seguidores detectam o timeout, iniciam uma nova eleição e retomam a coordenação automaticamente.

## Cenários de teste

### Cenário normal
Neste cenário, os três nodos participam da corrida normalmente, com eleição, coordenação, replicação e encerramento coordenado.

### Cenário com falha
Neste cenário, o nodo líder é derrubado de forma controlada durante a execução. Após o timeout, um novo líder é eleito e a corrida continua sem reinicializar o sistema.

## Compilação

```bash
make clean
make
```

## Execução

### Cenário 1 — execução normal

Em terminais diferentes:

```bash
./bin/skate_node 1
./bin/skate_node 2
./bin/skate_node 3
```

### Cenário 2 — demonstração com falha do líder

Em terminais diferentes:

```bash
./bin/skate_node_demo_failure 1
./bin/skate_node_demo_failure 2
./bin/skate_node_demo_failure 3
```

## Exemplo de fluxo

```text
Descoberta
  ↓
Eleição de líder
  ↓
Coordenação da corrida
  ↓
Replicação de estado
  ↓
Snapshot
  ↓
Timeout / falha
  ↓
Nova eleição
  ↓
Continuidade da corrida
```

## Logs importantes

Alguns eventos que podem aparecer durante a execução:

- `NODE_BOOTSTRAP`
- `HELLO_BROADCAST`
- `HELLO_RECEIVED`
- `ELECTION_STARTED`
- `COORDINATOR_BROADCAST`
- `COORDINATOR_RECEIVED`
- `RACE_STARTED`
- `STATE_REPLICATION_RECEIVED`
- `SNAPSHOT_MARKER_RECEIVED`
- `SNAPSHOT_STATE_RECEIVED`
- `LEADER_TIMEOUT`
- `DEMO_LEADER_FAILURE_TRIGGERED` [

## Objetivo do projeto

O objetivo principal é demonstrar, de forma prática, como a eleição de líder pode ser usada para coordenar funções em sistemas distribuídos, e como replicação e snapshot ajudam a dar robustez ao sistema diante de falhas.

## Demonstração

Link da demonstração do funcionamento do sistema:

[Vídeo da demo](https://drive.google.com/file/d/1673avSSdqvgyQUxz3Cpf4dV2EgAN3bw0/view?usp=sharing)

## Referências

- MICROSOFT. *Leader Election pattern*. Azure Architecture Center, 2024.
- CSE 138 NOTES. *Snapshots of Distributed Systems*. 2022.
- MERMAID EDITOR. *Flowchart Syntax Guide*.
- QUESTDB. *Leader Election*. 2026. 